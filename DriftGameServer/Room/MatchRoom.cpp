#include "Room/MatchRoom.h"

#include <algorithm>
#include <array>
#include <cmath>

bool MatchRoom::CanJoin(uint32_t carParamsHash, JoinRejectReason& outReason) const
{
    // レース中は途中参加も再入室も受け付けない
    if (m_phase != MatchPhase::Lobby)
    {
        outReason = JoinRejectReason::RaceInProgress;
        return false;
    }

    if (m_members.size() >= MAX_MEMBERS)
    {
        outReason = JoinRejectReason::RoomFull;
        return false;
    }

    // 他車の外挿は「全員が同じ車の性能で走る」前提なので、部屋の基準と違う設定では入れない
// （car_physics.json を書き換えて性能を上げた人も入れない。ただしハッシュそのものを偽る相手は防げない）
    const std::optional<uint32_t> required = GetRequiredCarParamsHash();
    if (required && carParamsHash != *required)
    {
        outReason = JoinRejectReason::CarSettingsMismatch;
        return false;
    }

    return true;
}

std::optional<uint32_t> MatchRoom::GetRequiredCarParamsHash() const
{
    // 公式の値があれば、それが正しい値（最初に入る人も比べる。改造した人がホストになって基準を決めることはできない）
    if (m_officialCarParamsHash) return m_officialCarParamsHash;

    // 公式の値が無ければ、最初に入った人の値が基準（開発中に車の性能を調整しながら試すため）
    if (!m_members.empty()) return m_firstMemberCarParamsHash;
    return std::nullopt;
}

void MatchRoom::AddMember(uint8_t id, uint32_t carParamsHash)
{
    // 公式の値が無い時は、部屋が空の時に入った人（ホスト）の車の性能を、この部屋の基準にする
    if (!m_officialCarParamsHash && m_members.empty()) m_firstMemberCarParamsHash = carParamsHash;

    Member member;
    member.id = id;
    m_members.push_back(member);
}

void MatchRoom::RemoveMember(uint8_t id)
{
    std::erase_if(m_members, [id](const Member& m) { return m.id == id; });

    // リザルトに残っていた最後の1人が抜けたら、ここでロビーに戻る
    UpdatePhase();
}

bool MatchRoom::SetReady(uint8_t id, bool isReady)
{
    Member* member = FindMember(id);
    if (member == nullptr || !member->isInLobby) return false;

    member->isReady = isReady;
    return true;
}

bool MatchRoom::TryStartRace(uint8_t requesterId, uint64_t nowMs)
{
    if (m_phase != MatchPhase::Lobby) return false;
    if (m_members.empty() || m_members.size() < MIN_MEMBERS_TO_START) return false;

    // 開始できるのはホストだけ
    if (m_members.front().id != requesterId) return false;

    for (const Member& member : m_members)
    {
        if (!member.isReady) return false;
    }

    m_phase = MatchPhase::InRace;
    m_raceStartedMs = nowMs;
    m_goTimeMs = 0;
    m_isCountdownStarted = false;
    m_hasFinisher = false;
    m_finishWindowEndMs = 0;
    m_allFinishedMs = 0;
    m_isResultSent = false;

    // 前のレースの状態をまとめてリセットする
    for (Member& member : m_members)
    {
        const uint8_t id = member.id;
        member = Member{};
        member.id = id;
        member.isInLobby = false;

        // GO の時刻が決まるまでも、進行度を抑えておく（先に「ゴールした」と送っておき、GO の直後に報告する嘘を防ぐ）
        member.checkpoints.Start(m_checkpoints, CheckpointTracker::NOT_STARTED);
    }
    return true;
}

void MatchRoom::MarkLoaded(uint8_t id)
{
    if (m_phase != MatchPhase::InRace) return;

    if (Member* member = FindMember(id))
    {
        member->isLoaded = true;
    }
}

bool MatchRoom::TryBeginCountdown(uint64_t nowMs)
{
    if (m_phase != MatchPhase::InRace || m_isCountdownStarted) return false;

    // 読み込みが遅い人を待ち続けて、他の全員を止めないようにする
    const bool isTimedOut = (nowMs - m_raceStartedMs >= LOAD_TIMEOUT_MS);
    if (!isTimedOut && !IsEveryoneLoaded()) return false;

    m_isCountdownStarted = true;
    m_goTimeMs = nowMs + RACE_START_DELAY_MS;
    for (Member& member : m_members) member.checkpoints.Start(m_checkpoints, m_goTimeMs);
    return true;
}

bool MatchRoom::IsEveryoneLoaded() const
{
    for (const Member& member : m_members)
    {
        if (!member.isLoaded) return false;
    }
    return true;
}

void MatchRoom::UpdatePosition(uint8_t id, float x, float z, uint64_t nowMs)
{
    // GO の時刻が決まるまでは、どの位置も「走った」ことにならない
    if (m_phase != MatchPhase::InRace || !m_isCountdownStarted) return;

    if (Member* member = FindMember(id))
    {
        member->checkpoints.OnPosition(x, z, nowMs);
    }
}

float MatchRoom::UpdateProgress(uint8_t id, float raceProgress, uint64_t nowMs)
{
    if (m_phase != MatchPhase::InRace || !std::isfinite(raceProgress)) return raceProgress;

    Member* member = FindMember(id);
    if (member == nullptr) return raceProgress;

    // 進行度は本人の申告なので、位置で確かめた分までしか認めない
    // （ここで抑えれば、下の「まだゴール前」の時刻・完走の確定・未完走の順位のどれも、嘘の進行度に引っ張られない）
    raceProgress = member->checkpoints.LimitProgress(raceProgress);
    member->raceProgress = raceProgress;

    // まだゴール前だと分かっている最後の時刻を控える（これより前のゴールタイムはありえない）
    if (raceProgress < FINISH_PROGRESS)
    {
        member->lastBeforeFinishMs = nowMs;
    }

    // 報告が先にTCPで届いていた場合は、進行度が追いついたここで確定する
    TryConfirmFinish(*member, nowMs);
    return raceProgress;
}

bool MatchRoom::ReportFinish(uint8_t id, uint32_t reportedMs, uint64_t nowMs)
{
    if (m_phase != MatchPhase::InRace || !m_isCountdownStarted || m_isResultSent) return false;
    if (nowMs < m_goTimeMs) return false;

    Member* member = FindMember(id);
    if (member == nullptr || member->hasReported) return false;

    // 受け取った時刻と矛盾しない範囲に丸める
    // ・GOから今までより長いタイムはありえない
    // ・届くまでに時間がかかりすぎた報告は、その分だけ遅いタイムとして扱う
    const uint64_t elapsedMs = nowMs - m_goTimeMs;
    const uint64_t earliestMs = (elapsedMs > MAX_REPORT_DELAY_MS) ? elapsedMs - MAX_REPORT_DELAY_MS : 0;

    member->hasReported = true;
    member->reportedTimeMs = static_cast<uint32_t>(std::clamp<uint64_t>(reportedMs, earliestMs, elapsedMs));

    // 進行度がすでにゴールに届いていればここで確定し、まだならUDPが追いつくのを待つ
    TryConfirmFinish(*member, nowMs);
    return true;
}

void MatchRoom::TryConfirmFinish(Member& member, uint64_t nowMs)
{
    if (member.hasFinished || !member.hasReported) return;

    // 報告だけでは完走にしない。車の進行度がゴールに届いているのを確かめる
    if (member.raceProgress < FINISH_PROGRESS) return;

    // 「まだゴール前」の進行度を受け取った時刻より前には、ゴールできていない
    // （その座標は受信より少し前に計算されたものなので、届くまでの遅れの上限だけ余裕を見る）
    uint64_t earliestMs = 0;
    if (member.lastBeforeFinishMs > m_goTimeMs + MAX_UPDATE_DELAY_MS)
    {
        earliestMs = member.lastBeforeFinishMs - m_goTimeMs - MAX_UPDATE_DELAY_MS;
    }

    member.hasFinished = true;
    member.finishTimeMs = static_cast<uint32_t>(std::max<uint64_t>(member.reportedTimeMs, earliestMs));

    // 1位のゴールから、結果を出すまでの期限を決める
    if (!m_hasFinisher)
    {
        m_hasFinisher = true;
        m_finishWindowEndMs = nowMs + FINISH_WINDOW_MS;
    }
}

bool MatchRoom::TryBuildResult(uint64_t nowMs, PacketRaceResult& outResult)
{
    if (m_phase != MatchPhase::InRace || m_isResultSent || !m_hasFinisher) return false;

    // 途中で抜けた人がいても、残り全員がゴールしていれば早めに締める
    if (m_allFinishedMs == 0 && IsEveryoneFinished())
    {
        m_allFinishedMs = nowMs;
    }

    const bool isWindowOver = (nowMs >= m_finishWindowEndMs);
    const bool isAllDone = (m_allFinishedMs != 0 && nowMs >= m_allFinishedMs + ALL_FINISHED_DELAY_MS);
    if (!isWindowOver && !isAllDone) return false;

    std::array<const Member*, MAX_MEMBERS> order{};
    size_t count = 0;
    for (const Member& member : m_members)
    {
        if (count >= order.size()) break;
        order[count++] = &member;
    }

    // 完走者はタイム順、未完走は進んでいる順（同じなら入室順）
    std::stable_sort(order.begin(), order.begin() + static_cast<std::ptrdiff_t>(count),
        [](const Member* a, const Member* b)
        {
            if (a->hasFinished != b->hasFinished) return a->hasFinished;
            if (a->hasFinished) return a->finishTimeMs < b->finishTimeMs;
            return a->raceProgress > b->raceProgress;
        });

    outResult.entryCount = static_cast<uint8_t>(count);
    for (size_t i = 0; i < count; ++i)
    {
        outResult.entries[i].clientId = order[i]->id;
        outResult.entries[i].finishTimeMs = order[i]->hasFinished ? order[i]->finishTimeMs : DNF_TIME_MS;
    }

    m_isResultSent = true;
    return true;
}

void MatchRoom::ReturnToLobby(uint8_t id)
{
    Member* member = FindMember(id);
    if (member == nullptr) return;

    member->isInLobby = true;
    member->isReady = false;
    UpdatePhase();
}

MatchRoom::Member* MatchRoom::FindMember(uint8_t id)
{
    for (Member& member : m_members)
    {
        if (member.id == id) return &member;
    }
    return nullptr;
}

bool MatchRoom::IsEveryoneFinished() const
{
    for (const Member& member : m_members)
    {
        if (!member.hasFinished) return false;
    }
    return !m_members.empty();
}

void MatchRoom::UpdatePhase()
{
    if (m_phase != MatchPhase::InRace) return;

    for (const Member& member : m_members)
    {
        if (!member.isInLobby) return;
    }

    // 全員がロビーに戻った（または誰もいなくなった）
    m_phase = MatchPhase::Lobby;
}