#include "MatchController.h"

#include <cstdio>
#include <iostream>
#include <random>

namespace
{
    /**
     * @brief 入室ごとのトークンを作る（0 は「まだ無い」の意味なので使わない）
     * @details std::random_device は Windows では OS の暗号用の乱数を使うので、前の値から次を推測されにくい
     * @return 0 以外の乱数
     */
    uint32_t GenerateSessionToken()
    {
        std::random_device device;
        uint32_t token = NO_SESSION_TOKEN;
        while (token == NO_SESSION_TOKEN)
        {
            token = static_cast<uint32_t>(device());
        }
        return token;
    }

    /// @brief 入室を断った理由（ログ用）
    const char* ToString(JoinRejectReason reason)
    {
        switch (reason)
        {
        case JoinRejectReason::RoomFull:            return "room is full";
        case JoinRejectReason::RaceInProgress:      return "race in progress";
        case JoinRejectReason::VersionMismatch:     return "protocol version mismatch";
        case JoinRejectReason::CarSettingsMismatch: return "car settings mismatch";
        }
        return "unknown";
    }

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

    if (header.type == PacketType::Join)
    {
        HandleJoin(session, packet);
        return;
    }

    // 入室前の相手からは Join 以外を受け付けない
    if (!session.IsJoined()) return;

    switch (header.type)
    {
    case PacketType::Ready:        HandleReady(session, packet, nowMs);        break;
    case PacketType::LoadComplete: m_room.MarkLoaded(session.GetId());          break;
    case PacketType::FinishReport: HandleFinishReport(session, packet, nowMs); break;
    case PacketType::ItemClaim:    HandleItemClaim(session, packet, nowMs);    break;
    case PacketType::LobbyReturn:  HandleLobbyReturn(session);                 break;

    case PacketType::Heartbeat:
        // 受信時刻の更新は、読み込んだ時に TcpSession が済ませている
        break;

    default:
        std::cout << "[Security] Client " << static_cast<int>(session.GetId())
            << " sent an unexpected packet type (" << static_cast<int>(header.type) << "). Dropped.\n";
        break;
    }
}

void MatchController::HandleJoin(TcpSession& session, const std::vector<char>& packet)
{
    if (session.IsJoined())
    {
        std::cout << "[Security] Duplicate Join from client " << static_cast<int>(session.GetId()) << ". Ignored.\n";
        return;
    }

    // ビルドの食い違いは原因の分かりにくい不具合になるので、入口で弾く
    PacketJoin join;
    if (!TryParsePacket(packet.data(), packet.size(), join) || join.protocolVersion != PROTOCOL_VERSION)
    {
        Reject(session, JoinRejectReason::VersionMismatch);
        return;
    }

    JoinRejectReason reason;
    if (!m_room.CanJoin(join.carParamsHash, reason))
    {
        // 車の設定の食い違いは、どの値どうしが違ったかを残す（直す時に、どの PC のファイルかが分かる）
        const std::optional<uint32_t> required = m_room.GetRequiredCarParamsHash();
        if (reason == JoinRejectReason::CarSettingsMismatch && required)
        {
            char text[96];
            std::snprintf(text, sizeof(text), "[Match] Car settings differ (required: %08X, client: %08X).\n",
                *required, join.carParamsHash);
            std::cout << text;
        }
        Reject(session, reason);
        return;
    }

    uint8_t id = 0;
    if (!m_idAllocator.Allocate(join.header.clientId, m_sessions.GetAll(), id))
    {
        Reject(session, JoinRejectReason::RoomFull);
        return;
    }

    if (id != join.header.clientId)
    {
        std::cout << "[TCP] Client ID " << static_cast<int>(join.header.clientId)
            << " was already in use. Reassigned to " << static_cast<int>(id) << ".\n";
    }

    Admit(session, id, join.carParamsHash);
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
            std::cout << "[Match] Start request from client " << static_cast<int>(id) << " was rejected.\n";
            return;
        }

        std::cout << "[Match] Race started. Waiting for everyone to load...\n";

        // ホスト自身にも送り、全員が同じ合図で読み込みを始める
        m_sessions.BroadcastToJoined(PacketReady{ MakeHeader<PacketReady>(PacketType::Ready, id), ReadyState::StartGame });
        return;
    }

    const bool isReady = (ready.state == ReadyState::Ready);
    if (!m_room.SetReady(id, isReady)) return;

    // ID はサーバーが確定させた値に差し替え、状態も正規化してから中継する
    m_sessions.BroadcastToJoined(PacketReady{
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

void MatchController::ReplyIfRejected(TcpSession& session, uint8_t boxId, ItemClaimStatus status)
{
    // 受け付けなかった請求は、本人の画面で仮に取った表示になっているので、本人にだけ「誰も取っていない」を返して取り消してもらう
    // （箱が取り合いの途中なら、窓が閉じた時の結果が全員に届くので返さない）
    if (!IsRejected(status) || m_items.IsDeciding(boxId)) return;

    session.Send(PacketItemResult{
        MakeHeader<PacketItemResult>(PacketType::ItemResult, 0),
        boxId, NO_ITEM_WINNER, NO_ITEM_WINNER, 0, 0 });
}

void MatchController::HandleLobbyReturn(const TcpSession& session)
{
    const MatchPhase phaseBefore = m_room.GetPhase();
    m_room.ReturnToLobby(session.GetId());
    LogIfReturnedToLobby(phaseBefore);
}

// ============================================================
// 入室
// ============================================================
void MatchController::Admit(TcpSession& session, uint8_t id, uint32_t carParamsHash)
{
    // UDP で本人だと確かめるためのトークンを決める（値そのものはログに出さない）
    const uint32_t sessionToken = GenerateSessionToken();
    session.Join(id, sessionToken);
    std::cout << "[TCP] Client ID " << static_cast<int>(id) << " joined.\n";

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
        std::snprintf(text, sizeof(text), "[Match] Car settings of this room: %08X (set by the first player).\n", carParamsHash);
        std::cout << text;
    }

    // 既存プレイヤーの「後」に送ることで、本人のリストが「既存…→自分」の順になる
    // トークンは TCP で本人にだけ渡す（他の人には教えない）
    session.Send(PacketJoinAccepted{ MakeHeader<PacketJoinAccepted>(PacketType::JoinAccepted, id), sessionToken });

    // 既存プレイヤーへ新規参加を通知する
    m_sessions.BroadcastToJoined(MakeHeader<PacketHeader>(PacketType::Join, id), &session);
}

void MatchController::Reject(TcpSession& session, JoinRejectReason reason)
{
    std::cout << "[TCP] Join rejected: " << ToString(reason) << "\n";

    // 理由を送ってから切断する（送り残しはセッション破棄時に送る）
    session.Send(PacketJoinRejected{ MakeHeader<PacketJoinRejected>(PacketType::JoinRejected, 0), reason });
    session.MarkForClose();
}

// ============================================================
// 通知
// ============================================================
void MatchController::Update(uint64_t nowMs)
{
    SendCountdownIfReady(nowMs);
    SendItemDecisions(nowMs);
    SendResultIfReady(nowMs);
}

void MatchController::SendCountdownIfReady(uint64_t nowMs)
{
    const bool isEveryoneLoaded = m_room.IsEveryoneLoaded();
    if (!m_room.TryBeginCountdown(nowMs)) return;

    std::cout << (isEveryoneLoaded
        ? "[Match] Everyone loaded. Countdown started.\n"
        : "[Match] Load timed out. Countdown started without waiting.\n");

    // 箱はすべて空きに戻し、GO から取れるようにする（GO より前に触ったことにはできない）
    m_items.Start(m_room.GetGoTimeMs());

    // 残り時間ではなく「GO のサーバー時刻」を送る（届くまでの遅延に関係なく、全員が同じ瞬間に GO）
    m_sessions.BroadcastToJoined(PacketCountdown{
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
    m_sessions.BroadcastToJoined(result);

    // レースが終わったので、アイテムの請求はもう受け付けない
    LogItemSummary();
    m_items.Stop();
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
        char text[192];
        std::snprintf(text, sizeof(text), "[Item] Box %d -> client %d (%d claim(s)).%s\n",
            static_cast<int>(decision.boxId), static_cast<int>(decision.winnerId), static_cast<int>(decision.claimCount),
            (decision.winnerId != decision.firstArrivedId) ? " Decided by touch time, not by arrival order." : "");
        std::cout << text;

        // 全員に同じ結果を配る。箱が戻る時刻もサーバー時刻で送るので、全員の画面で同時に戻る
        m_sessions.BroadcastToJoined(PacketItemResult{
            MakeHeader<PacketItemResult>(PacketType::ItemResult, 0),
            decision.boxId, decision.winnerId, decision.firstArrivedId,
            static_cast<uint32_t>(decision.winnerTouchMs), static_cast<uint32_t>(decision.respawnMs) });
    }
}

void MatchController::OnClientLeft(uint8_t id)
{
    std::cout << "[TCP] Client ID " << static_cast<int>(id) << " left.\n";

    const MatchPhase phaseBefore = m_room.GetPhase();
    m_room.RemoveMember(id);
    LogIfReturnedToLobby(phaseBefore);

    // 残った全員に通知し、その人の車や参加枠を片付けさせる
    m_sessions.BroadcastToJoined(MakeHeader<PacketHeader>(PacketType::Leave, id));
}

// ============================================================
// ログ
// ============================================================
void MatchController::LogResult(const PacketRaceResult& result) const
{
    // 報告されたタイムと確定したタイムを並べて出す（進行度で補正したかがログで分かる）
    std::cout << "[Match] Race result:\n";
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
        "[Item] Race summary: %d taken, %d contested, %d decided differently from arrival order, "
        "%d missed the window, %d not near the box, %d without position, %d clamped, %d waited for position.\n",
        stats.decided, stats.contested, stats.reordered, stats.tooLate, stats.tooFar, stats.noTrail, stats.clamped, stats.waited);
    std::cout << text;
}

void MatchController::LogIfReturnedToLobby(MatchPhase phaseBefore) const
{
    if (phaseBefore == MatchPhase::InRace && m_room.GetPhase() == MatchPhase::Lobby)
    {
        std::cout << "[Match] Everyone is back in the lobby. Accepting new players.\n";
    }
}