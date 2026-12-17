#include "Game/Race/RaceManager.h"
#include "Game/Race/IRaceCourse.h"
#include "Game/Race/IRaceCar.h"
#include "Game/Race/IRaceVehicle.h"

#include <algorithm>
#include <utility>

void RaceManager::Init(IRaceCourse* course, IRaceCar* car, RaceSlotFinder findRaceSlot)
{
    m_course = course;
    m_car = car;
    m_findRaceSlot = std::move(findRaceSlot);
}

float RaceManager::GetRelativeProgress(const DirectX::XMFLOAT3& bumperPos, int hintIdx) const
{
    if (!m_course) return 0.0f;

    const int maxIdx = m_course->GetTotalPointsCount();
    const float goalIdx = static_cast<float>(m_course->GetGoalLineIndex());

    float relProg = m_course->FindProgress(bumperPos, hintIdx) - goalIdx;
    if (relProg < 0.0f) relProg += static_cast<float>(maxIdx);
    if (relProg >= static_cast<float>(maxIdx)) relProg -= static_cast<float>(maxIdx);
    return relProg;
}

void RaceManager::Update(const RaceJudgeInput& input)
{
    if (!m_course || !m_car) return;

    RaceData& raceData = m_car->GetRaceData();
    const float dt = input.dt;

    const DirectX::XMFLOAT3 carPos = m_car->GetPosition();
    const DirectX::XMFLOAT3 frontBumperPos = m_car->GetFrontBumperPos();
    const DirectX::XMFLOAT3 oldBumperPos = m_car->GetOldBumperPos();
    const uint32_t posTimeMs = m_car->GetPhysicsTimeMs();

    m_car->SetIsOnRoad(m_course->CheckOnRoad(carPos));

    const int goalIdx = m_course->GetGoalLineIndex();
    const int maxIdx = m_course->GetTotalPointsCount();
    const int currentIdx = raceData.GetCurrentPointIndex();

    const float oldProg = GetRelativeProgress(oldBumperPos, currentIdx);
    const float newProg = GetRelativeProgress(frontBumperPos, currentIdx);

    // 進行度の大きなジャンプでゴールラインの通過を判定する（物理演算に依存しない）
    const bool isCrossingForward = (oldProg > maxIdx * 0.8f && newProg < maxIdx * 0.2f);
    const bool isCrossingBackward = (oldProg < maxIdx * 0.2f && newProg > maxIdx * 0.8f);

    const int closestIdx = m_course->FindClosestPoint(frontBumperPos, currentIdx);
    raceData.SetCurrentPointIndex(closestIdx);
    raceData.UpdateLap(isCrossingForward, isCrossingBackward, newProg, closestIdx, goalIdx, maxIdx, dt);

    // 進行度はここで1回だけ求め、順位計算と送信で使い回す
    if (maxIdx > 0)
    {
        raceData.SetTotalProgress(static_cast<float>(raceData.GetVirtualLap()) + newProg / static_cast<float>(maxIdx));
    }

    DetectLocalFinish(isCrossingForward, oldProg, newProg, maxIdx, posTimeMs);

    m_car->SetOldPos(carPos);
    m_car->SetOldBumperPos(frontBumperPos);
    m_oldPosTimeMs = posTimeMs;

    if (m_currentState != RaceState::WaitSync && m_currentState != RaceState::Ranking)
    {
        CalculateRankings(input.otherCars);
    }

    if (m_currentState == RaceState::Racing || m_currentState == RaceState::Finished)
    {
        if (input.isOnline)
        {
            UpdateOnlineFinish(input);
        }
        else
        {
            UpdateOfflineFinish(dt);
        }
    }
    else if (m_currentState == RaceState::Ranking)
    {
        m_countdownTimer -= dt;
        if (m_countdownTimer <= 0.0f)
        {
            m_currentState = RaceState::ResultSelect;
        }
    }
}

DirectX::XMFLOAT2 RaceManager::GetAutoDriveTarget() const
{
    if (!m_course || !m_car) return { 0.0f, 0.0f };

    const int targetIdx = m_car->GetRaceData().GetCurrentPointIndex() + AUTO_DRIVE_LOOKAHEAD_POINTS;
    const DirectX::XMFLOAT3 targetPos = m_course->GetCenterPoint(targetIdx);
    return { targetPos.x, targetPos.z };
}

void RaceManager::DetectLocalFinish(bool isCrossingForward, float oldProg, float newProg, int maxIdx, uint32_t posTimeMs)
{
    RaceData& raceData = m_car->GetRaceData();

    if (!isCrossingForward || raceData.IsFinished() || !m_hasRaceStart) return;
    if (m_currentState != RaceState::Racing && m_currentState != RaceState::Finished) return;
    if (raceData.GetCurrentLap() <= TOTAL_LAPS) return;

    // ラインを越えた瞬間を前回と今回の位置の間で補間する
    // フレームの区切りでタイムを決めると、フレームレートの違いで最大1フレーム分の差が出る
    const float distBefore = static_cast<float>(maxIdx) - oldProg; // 前回の位置からラインまで
    const float distAfter = newProg;                               // ラインから今回の位置まで
    const float total = distBefore + distAfter;
    const float fraction = (total > 0.0f) ? std::clamp(distBefore / total, 0.0f, 1.0f) : 1.0f;

    // 時刻は32bitで一周するので、大小ではなく差分で前後を判定する
    const int32_t stepMs = static_cast<int32_t>(posTimeMs - m_oldPosTimeMs);

    uint32_t crossMs = posTimeMs;
    if (m_oldPosTimeMs != 0 && stepMs > 0)
    {
        crossMs = m_oldPosTimeMs + static_cast<uint32_t>(static_cast<float>(stepMs) * fraction);
    }

    raceData.SetFinished(true);
    raceData.SetFinishTimeMs(crossMs);
    m_localFinishTimeMs = static_cast<uint32_t>(std::max(0, static_cast<int32_t>(crossMs - m_raceStartMs)));
    m_hasGoalEvent = true;
}

bool RaceManager::ConsumeGoalEvent()
{
    const bool hasEvent = m_hasGoalEvent;
    m_hasGoalEvent = false;
    return hasEvent;
}

bool RaceManager::GetIsOnRoad() const
{
    if (!m_course || !m_car) return true;

    return m_course->CheckOnRoad(m_car->GetPosition());
}

void RaceManager::CalculateRankings(std::span<const IRaceVehicle* const> others)
{
    RaceData& raceData = m_car->GetRaceData();

    raceData.SetCurrentRank(CalculateRank(*m_car, others));
}

int RaceManager::CalculateRank(const IRaceVehicle& self, std::span<const IRaceVehicle* const> others)
{
    // 各車が自分で計算した進行度で比べる
    // 他車の位置から毎フレーム推測するより軽く、端末ごとの食い違いも起きにくい
    // ゴールした車は進行度ではなくゴールした順で比べる（左の順位表と同じ RaceOrder::IsAhead）
    const RaceOrderKey me = RaceOrder::MakeKey(self);
    int rank = 1;

    for (const IRaceVehicle* other : others)
    {
        if (RaceOrder::IsAhead(RaceOrder::MakeKey(*other), me))
        {
            ++rank;
        }
    }
    return rank;
}

void RaceManager::UpdateOnlineFinish(const RaceJudgeInput& input)
{
    // 誰かがゴールしたら結果待ちにする
    if (m_currentState == RaceState::Racing && IsAnyoneFinished(input.otherCars))
    {
        m_currentState = RaceState::Finished;
    }

    // 着順はサーバーが確定する。届いたら全員が同じ結果を表示する
    if (!input.serverResult) return;

    ApplyRaceResult(*input.serverResult);
    EnterRanking();
}

void RaceManager::UpdateOfflineFinish(float dt)
{
    if (!m_car->GetRaceData().IsFinished()) return;

    if (m_currentState == RaceState::Racing)
    {
        m_currentState = RaceState::Finished;
        m_countdownTimer = FINISH_DISPLAY_SEC;
    }

    m_countdownTimer -= dt;
    if (m_countdownTimer > 0.0f) return;

    // ソロは自分だけなので、そのまま1位で確定する
    m_finalRanking.fill(-1);
    m_finalTimes.fill(-1.0f);
    m_finalRanking[0] = 0;
    m_finalTimes[0] = static_cast<float>(m_localFinishTimeMs) / 1000.0f;

    EnterRanking();
}

void RaceManager::ApplyRaceResult(const RaceResult& result)
{
    m_finalRanking.fill(-1);
    m_finalTimes.fill(-1.0f);

    int rank = 0;

    for (const RaceResult::Entry& entry : result.entries)
    {
        if (rank >= static_cast<int>(m_finalRanking.size())) break;

        // 何Pかは開始時点の並びで決める（途中で誰かが抜けてもずれない）
        const int slot = m_findRaceSlot ? m_findRaceSlot(entry.clientId) : -1;
        if (slot < 0) continue;

        m_finalRanking[rank] = slot;
        if (entry.finishTimeMs)
        {
            m_finalTimes[rank] = static_cast<float>(*entry.finishTimeMs) / 1000.0f;
        }
        ++rank;
    }
}

void RaceManager::EnterRanking()
{
    m_currentState = RaceState::Ranking;
    m_countdownTimer = RANKING_DISPLAY_SEC;
}

bool RaceManager::IsAnyoneFinished(std::span<const IRaceVehicle* const> others) const
{
    if (m_car->IsFinished()) return true;

    // 他車は、このレースの GO より後にゴールしたものだけ数える。
    // 再戦の時、前のレースの結果画面で bot や相手が送っていた「ゴール済み」の座標が、ロビーにいる間は受け取られずに溜まり、
    // 次のレースの読み込み直後にまとめて届く。それを数えると、GO した瞬間に「誰かがゴールした」になり、
    // 自分はまだ走っているのにアイテムとスピードメーターが消えてしまう
    if (!m_hasRaceStart) return false;
    const uint32_t raceStartMs = m_raceStartMs;
    return std::any_of(others.begin(), others.end(),
        [raceStartMs](const IRaceVehicle* car)
        {
            return car->IsFinished() && static_cast<int32_t>(car->GetFinishTimeMs() - raceStartMs) > 0;
        });
}