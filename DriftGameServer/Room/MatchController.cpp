#include "Room/MatchController.h"

#include <cstdio>
#include <iostream>

namespace
{
    /// @brief アイテムの請求をどう扱ったか（ログ用）
    const char* ToString(ItemClaimStatus status)
    {
        switch (status)
        {
        case ItemClaimStatus::Accepted:     return "accepted";
        case ItemClaimStatus::Pending:      return "waiting for the position at that time";
        case ItemClaimStatus::NotStarted:   return "rejected (not in race)";
        case ItemClaimStatus::UnknownBox:   return "rejected (unknown box)";
        case ItemClaimStatus::NoTrail:      return "rejected (no position at that time)";
        case ItemClaimStatus::TooFar:       return "rejected (was not near the box at that time)";
        case ItemClaimStatus::Duplicate:    return "ignored (duplicate)";
        case ItemClaimStatus::AlreadyTaken: return "too late (already taken)";
        case ItemClaimStatus::TooLate:      return "too late (touched earlier than the winner, but missed the window)";
        }
        return "unknown";
    }

    /// @brief オイルを踏んだ知らせをどう扱ったか（ログ用）
    const char* ToString(OilHitStatus status)
    {
        switch (status)
        {
        case OilHitStatus::Accepted:   return "accepted";
        case OilHitStatus::UnknownOil: return "rejected (unknown oil)";
        case OilHitStatus::NotActive:  return "rejected (oil was not active at that time)";
        case OilHitStatus::AlreadyHit: return "ignored (already slipped on this oil)";
        }
        return "unknown";
    }

    /// @brief 受け付けなかった請求か（本人の仮の取得を取り消してもらう必要がある）
    bool IsRejected(ItemClaimStatus status)
    {
        return status == ItemClaimStatus::NotStarted || status == ItemClaimStatus::UnknownBox ||
            status == ItemClaimStatus::NoTrail || status == ItemClaimStatus::TooFar;
    }

    /// @brief 部屋の参加者を ID で探す（いなければ nullptr）
    const MatchRoom::Member* FindMember(const MatchRoom& room, uint8_t id)
    {
        for (const MatchRoom::Member& member : room.GetMembers())
        {
            if (member.id == id) return &member;
        }
        return nullptr;
    }
}

// ============================================================
// 届いたパケット
// ============================================================
void MatchController::HandlePacket(TcpSession& session, const std::vector<char>& packet, uint64_t nowMs)
{
    PacketHeader header;
    if (!TryParsePacket(packet.data(), packet.size(), header)) return;

    switch (header.type)
    {
    case PacketType::Ready:        HandleReady(session, packet, nowMs);        break;
    case PacketType::LoadComplete: m_room.MarkLoaded(session.GetId());          break;
    case PacketType::FinishReport: HandleFinishReport(session, packet, nowMs); break;
    case PacketType::ItemClaim:    HandleItemClaim(session, packet, nowMs);    break;
    case PacketType::OilPlace:     HandleOilPlace(session, packet, nowMs);     break;
    case PacketType::OilHit:       HandleOilHit(session, packet, nowMs);       break;
    case PacketType::LobbyReturn:  HandleLobbyReturn(session);                 break;

    default:
        std::cout << "[Security] Client " << static_cast<int>(session.GetId())
            << " sent an unexpected packet type (" << static_cast<int>(header.type) << "). Dropped.\n";
        break;
    }
}

void MatchController::HandleReady(TcpSession& session, const std::vector<char>& packet, uint64_t nowMs)
{
    PacketReady ready;
    if (!TryParsePacket(packet.data(), packet.size(), ready)) return;

    const uint8_t id = session.GetId();

    if (ready.state == ReadyState::StartGame)
    {
        // ホストか・全員準備完了かはサーバーだけが判定する
        if (!m_room.TryStartRace(id, nowMs))
        {
            std::cout << "[Match] Room " << GetRoomNumber() << ": start request from client "
                << static_cast<int>(id) << " was rejected.\n";
            return;
        }

        std::cout << "[Match] Room " << GetRoomNumber() << ": race started. Waiting for everyone to load...\n";

        // ホスト自身にも送り、全員が同じ合図で読み込みを始める
        Broadcast(PacketReady{ MakeHeader<PacketReady>(PacketType::Ready, id), ReadyState::StartGame });
        return;
    }

    const bool isReady = (ready.state == ReadyState::Ready);
    if (!m_room.SetReady(id, isReady)) return;

    // ID はサーバーが確定させた値に差し替え、状態も正規化してから中継する
    Broadcast(PacketReady{
        MakeHeader<PacketReady>(PacketType::Ready, id),
        isReady ? ReadyState::Ready : ReadyState::NotReady }, &session);
}

void MatchController::HandleFinishReport(TcpSession& session, const std::vector<char>& packet, uint64_t nowMs)
{
    PacketFinishReport report;
    if (!TryParsePacket(packet.data(), packet.size(), report)) return;

    const uint8_t id = session.GetId();
    if (!m_room.ReportFinish(id, report.raceTimeMs, nowMs))
    {
        std::cout << "[Match] Finish report from client " << static_cast<int>(id) << " was ignored.\n";
        return;
    }

    // 完走の確定は、進行度がゴールに届いたのを確かめてから MatchRoom が行う
    std::cout << "[Match] Finish report from client " << static_cast<int>(id)
        << " received: " << report.raceTimeMs << " ms\n";
}

void MatchController::HandleItemClaim(TcpSession& session, const std::vector<char>& packet, uint64_t nowMs)
{
    PacketItemClaim claim;
    if (!TryParsePacket(packet.data(), packet.size(), claim)) return;

    const uint8_t id = session.GetId();
    const ItemClaimStatus status = m_items.Claim(id, claim.boxId, claim.touchServerMs, m_trail, nowMs);

    // 触ってから届くまでの時間も出す（窓の長さを決め直す材料。符号付きなので、時計合わせの誤差で少し負になることもある）
    const int32_t ageMs = static_cast<int32_t>(static_cast<uint32_t>(nowMs) - claim.touchServerMs);
    char text[160];
    std::snprintf(text, sizeof(text), "[Item] Client %d claimed box %d (touched %d ms before arrival): %s\n",
        static_cast<int>(id), static_cast<int>(claim.boxId), static_cast<int>(ageMs), ToString(status));
    std::cout << text;

    ReplyIfRejected(session, claim.boxId, status);
}

void MatchController::HandleOilPlace(TcpSession& session, const std::vector<char>& packet, uint64_t nowMs)
{
    PacketOilPlace place;
    if (!TryParsePacket(packet.data(), packet.size(), place)) return;

    const uint8_t id = session.GetId();
    const std::optional<OilRecord> oil = m_oils.Place(id, place.placeServerMs, static_cast<uint32_t>(nowMs));
    if (!oil)
    {
        // 持っていないのに置いた（改造や、取得の確定より先に使った）。本人の画面には残るが、ほかの人には出さない
        std::cout << "[Item] Client " << static_cast<int>(id) << " placed oil without holding one. Ignored.\n";
        return;
    }

    std::cout << "[Item] Client " << static_cast<int>(id) << " placed oil " << oil->oilId << ".\n";

    // 置いた本人にも送る（自分の画面に先に出したオイルに、番号とサーバーの時刻を付けてもらう）
    BroadcastItemMessage(PacketOilPlaced{
        MakeHeader<PacketOilPlaced>(PacketType::OilPlaced, id),
        place.placeSeq, oil->oilId, place.posX, place.posY, place.posZ, oil->activeMs, oil->expireMs });
}

void MatchController::HandleOilHit(TcpSession& session, const std::vector<char>& packet, uint64_t nowMs)
{
    PacketOilHit hit;
    if (!TryParsePacket(packet.data(), packet.size(), hit)) return;

    // 滑ったかは本人の画面で決めてある。サーバーは、そのオイルがその時刻に効いていたかだけを確かめる
    const uint8_t id = session.GetId();
    const OilHitStatus status = m_oils.Hit(id, hit.oilId, hit.hitServerMs);
    const int32_t ageMs = static_cast<int32_t>(static_cast<uint32_t>(nowMs) - hit.hitServerMs);
    std::cout << "[Item] Client " << static_cast<int>(id) << " slipped on oil " << hit.oilId
        << " (" << ageMs << " ms ago): " << ToString(status) << "\n";
    if (status != OilHitStatus::Accepted) return;

    // 踏んだ時刻からのスピンを、計算し直しで認める
    m_motion.Effects().ConfirmSpin(id, hit.hitServerMs);

    // 部屋の全員に知らせる（置いた人の画面に「○P がスピン！」を出す。スピンそのものは車の状態で届く）
    hit.header = MakeHeader<PacketOilHit>(PacketType::OilHit, id);
    BroadcastItemMessage(hit);
}

void MatchController::ReplyIfRejected(TcpSession& session, uint8_t boxId, ItemClaimStatus status)
{
    // 受け付けなかった請求は、本人の画面で仮に取った表示になっているので、本人にだけ「誰も取っていない」を返して取り消してもらう
    // （箱が取り合いの途中なら、窓が閉じた時の結果が全員に届くので返さない）
    if (!IsRejected(status) || m_items.IsDeciding(boxId)) return;

    SendItemMessage(session, PacketItemResult{
        MakeHeader<PacketItemResult>(PacketType::ItemResult, 0),
        boxId, NO_ITEM_WINNER, NO_ITEM_WINNER, 0, 0, ItemKind::Dash });
}

void MatchController::HandleLobbyReturn(const TcpSession& session)
{
    const MatchPhase phaseBefore = m_room.GetPhase();
    m_room.ReturnToLobby(session.GetId());
    LogIfReturnedToLobby(phaseBefore);
}

// ============================================================
// 部屋に入る・出る
// ============================================================
void MatchController::Admit(TcpSession& session)
{
    const uint8_t id = session.GetId();
    const uint32_t carParamsHash = session.GetCarParamsHash();
    std::cout << "[Match] Client ID " << static_cast<int>(id) << " entered room " << GetRoomNumber() << ".\n";

    // 既存プレイヤーを入室順に、準備状態と一緒に教える
    // クライアントは届いた順に並べるので、この順序がそのままスタートグリッドになる
    for (const MatchRoom::Member& member : m_room.GetMembers())
    {
        session.Send(MakeHeader<PacketHeader>(PacketType::Join, member.id));
        session.Send(PacketReady{
            MakeHeader<PacketReady>(PacketType::Ready, member.id),
            member.isReady ? ReadyState::Ready : ReadyState::NotReady });
    }

    const bool isFirstMember = m_room.GetMembers().empty();
    m_room.AddMember(id, carParamsHash);

    // 公式の値が無い時は、最初の1人の車の性能がこの部屋の基準になる
    if (isFirstMember && !m_room.GetOfficialCarParamsHash().has_value())
    {
        char text[96];
        std::snprintf(text, sizeof(text), "[Match] Car settings of room %d: %08X (set by the first player).\n",
            GetRoomNumber(), carParamsHash);
        std::cout << text;
    }

    // 既存プレイヤーの「後」に送ることで、本人のリストが「既存…→自分」の順になる
    session.Send(PacketRoomEntered{ MakeHeader<PacketRoomEntered>(PacketType::RoomEntered, id), m_roomId });

    // 既存プレイヤーへ新規参加を通知する
    Broadcast(MakeHeader<PacketHeader>(PacketType::Join, id), &session);
}

void MatchController::RemoveMember(uint8_t id)
{
    std::cout << "[Match] Client ID " << static_cast<int>(id) << " left room " << GetRoomNumber() << ".\n";

    const MatchPhase phaseBefore = m_room.GetPhase();
    m_room.RemoveMember(id);
    LogIfReturnedToLobby(phaseBefore);

    // 残った全員に通知し、その人の車や参加枠を片付けさせる（出た本人はもう部屋にいないので届かない）
    Broadcast(MakeHeader<PacketHeader>(PacketType::Leave, id));
}

// ============================================================
// 通知
// ============================================================
void MatchController::Update(uint64_t nowMs)
{
    SendCountdownIfReady(nowMs);
    SendItemDecisions(nowMs);
    SendResultIfReady(nowMs);
    m_oils.RemoveExpired(static_cast<uint32_t>(nowMs));
}

void MatchController::SendCountdownIfReady(uint64_t nowMs)
{
    const bool isEveryoneLoaded = m_room.IsEveryoneLoaded();
    if (!m_room.TryBeginCountdown(nowMs)) return;

    std::cout << "[Match] Room " << GetRoomNumber() << (isEveryoneLoaded
        ? ": everyone loaded. Countdown started.\n"
        : ": load timed out. Countdown started without waiting.\n");

    // 箱はすべて空きに戻し、GO から取れるようにする（GO より前に触ったことにはできない）
    m_items.Start(m_room.GetGoTimeMs());

    // 持ち物とオイルもレースごとに消す
    m_oils.Reset();

    // 車の動きの計算し直しも、レースごとに起点と集計を消す（前のレースのゴール地点から、スタート地点へ飛んだと見ないように）
    for (const MatchRoom::Member& member : m_room.GetMembers()) m_motion.ResetClient(member.id);

    // 残り時間ではなく「GO のサーバー時刻」を送る（届くまでの遅延に関係なく、全員が同じ瞬間に GO）
    Broadcast(PacketCountdown{
        MakeHeader<PacketCountdown>(PacketType::Countdown, 0),
        static_cast<uint32_t>(nowMs),
        static_cast<uint32_t>(m_room.GetGoTimeMs()) });
}

void MatchController::SendResultIfReady(uint64_t nowMs)
{
    PacketRaceResult result = {};
    if (!m_room.TryBuildResult(nowMs, result)) return;

    result.header = MakeHeader<PacketRaceResult>(PacketType::RaceResult, 0);
    LogResult(result);

    // 全員に同じ結果を配る（端末ごとに順位が食い違わない）
    Broadcast(result);

    // レースが終わったので、アイテムの請求はもう受け付けない
    LogItemSummary();
    m_items.Stop();

    LogMotionSummary();
}

void MatchController::LogMotionSummary() const
{
    std::cout << "[Resim] Room " << GetRoomNumber() << ": gaps between the reported car states and the server's re-simulation"
        << " (cars with repeated large gaps are not relayed)\n";
    for (const MatchRoom::Member& member : m_room.GetMembers())
    {
        std::cout << CarMotionVerifier::FormatSummary(member.id, m_motion.Summarize(member.id)) << "\n";
    }
}

void MatchController::SendItemDecisions(uint64_t nowMs)
{
    m_itemDecisions.clear();
    m_deferredClaims.clear();
    m_items.Update(nowMs, m_trail, m_itemDecisions, m_deferredClaims);

    // 座標を待ってから判定した請求も、届いた時と同じようにログに出し、断ったものは本人に返す
    for (const ItemDeferredClaim& deferred : m_deferredClaims)
    {
        char text[160];
        std::snprintf(text, sizeof(text), "[Item] Client %d claim for box %d (after waiting %d ms for the position): %s\n",
            static_cast<int>(deferred.clientId), static_cast<int>(deferred.boxId), static_cast<int>(deferred.waitedMs),
            ToString(deferred.status));
        std::cout << text;

        // 待っている間に切断した人には返さない
        if (TcpSession* session = m_sessions.FindJoined(deferred.clientId))
        {
            ReplyIfRejected(*session, deferred.boxId, deferred.status);
        }
    }

    for (const ItemDecision& decision : m_itemDecisions)
    {
        // 何が出るかは、ここで1回だけサイコロを振る（全員に同じ結果を配る）
        const ItemKind kind = m_oils.GiveItem(decision.winnerId);

        // ダッシュを持っている人だけ、ダッシュ中の動きを計算し直しで認める
        m_motion.Effects().GrantItem(decision.winnerId, kind);

        char text[192];
        std::snprintf(text, sizeof(text), "[Item] Box %d -> client %d (%d claim(s)): %s.%s\n",
            static_cast<int>(decision.boxId), static_cast<int>(decision.winnerId), static_cast<int>(decision.claimCount),
            (kind == ItemKind::Oil) ? "oil" : "dash",
            (decision.winnerId != decision.firstArrivedId) ? " Decided by touch time, not by arrival order." : "");
        std::cout << text;

        // 全員に同じ結果を配る。箱が戻る時刻もサーバー時刻で送るので、全員の画面で同時に戻る
        BroadcastItemMessage(PacketItemResult{
            MakeHeader<PacketItemResult>(PacketType::ItemResult, 0),
            decision.boxId, decision.winnerId, decision.firstArrivedId,
            static_cast<uint32_t>(decision.winnerTouchMs), static_cast<uint32_t>(decision.respawnMs), kind });
    }
}

// ============================================================
// ログ
// ============================================================
void MatchController::LogResult(const PacketRaceResult& result) const
{
    // 報告されたタイムと確定したタイムを並べて出す（進行度で補正したかがログで分かる）
    std::cout << "[Match] Room " << GetRoomNumber() << ": race result:\n";
    for (int i = 0; i < result.entryCount; ++i)
    {
        const RaceResultEntry entry = result.entries[i];
        std::cout << "  " << (i + 1) << ". client " << static_cast<int>(entry.clientId);

        const MatchRoom::Member* member = FindMember(m_room, entry.clientId);
        if (entry.finishTimeMs == DNF_TIME_MS)
        {
            std::cout << "  DNF";
            if (member != nullptr && member->hasReported)
            {
                std::cout << " (report " << member->reportedTimeMs << " ms was not confirmed by progress)";
            }
        }
        else
        {
            const uint32_t finishTimeMs = entry.finishTimeMs;
            std::cout << "  " << finishTimeMs << " ms";
            if (member != nullptr && member->reportedTimeMs != finishTimeMs)
            {
                std::cout << " (reported " << member->reportedTimeMs << " ms, corrected by progress)";
            }
        }
        std::cout << "\n";
    }
}

void MatchController::LogItemSummary() const
{
    const ItemArbiterStats& stats = m_items.GetStats();
    char text[256];
    std::snprintf(text, sizeof(text),
        "[Item] Room %d race summary: %d taken, %d contested, %d decided differently from arrival order, "
        "%d missed the window, %d not near the box, %d without position, %d clamped, %d waited for position.\n",
        GetRoomNumber(), stats.decided, stats.contested, stats.reordered, stats.tooLate, stats.tooFar, stats.noTrail, stats.clamped, stats.waited);
    std::cout << text;
}

void MatchController::LogIfReturnedToLobby(MatchPhase phaseBefore) const
{
    if (phaseBefore == MatchPhase::InRace && m_room.GetPhase() == MatchPhase::Lobby)
    {
        std::cout << "[Match] Room " << GetRoomNumber() << ": everyone is back in the lobby. Accepting new players.\n";
    }
}