#include "Connection/UdpRelay.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <iostream>
#include <optional>

// ============================================================
// 受信
// ============================================================
bool UdpRelay::LogThrottle::ShouldLog(uint64_t nowMs)
{
    if (nowMs - m_lastLogMs < m_intervalMs) return false;
    m_lastLogMs = nowMs;
    return true;
}

void UdpRelay::ReceiveAll(uint64_t nowMs)
{
    char buffer[MAX_PACKET_SIZE];

    for (int i = 0; i < MAX_DATAGRAMS_PER_TICK; ++i)
    {
        int received = 0;
        sockaddr_in from = {};

        switch (m_sockets.ReceiveDatagram(buffer, static_cast<int>(sizeof(buffer)), received, from))
        {
        case ServerSockets::ReceiveResult::Received:
            HandleDatagram(buffer, static_cast<size_t>(received), from, nowMs);
            break;

        case ServerSockets::ReceiveResult::Skipped:
            // 1件分のエラーなので、後続は読み続ける
            break;

        case ServerSockets::ReceiveResult::Empty:
        case ServerSockets::ReceiveResult::Failed:
            return;
        }
    }
}

void UdpRelay::HandleDatagram(const char* data, size_t size, const sockaddr_in& from, uint64_t nowMs)
{
    PacketHeader header;
    if (!TryParsePacket(data, size, header)) return;

    if (header.type == PacketType::Reliable)
    {
        // RUDP は長さが決まっていないので、長さ・フラグ・中の知らせの長さがすべて合うものだけ扱う
        PacketReliable head;
        size_t payloadOffset = 0;
        size_t payloadSize = 0;
        if (!ParseReliablePacket(data, size, head, payloadOffset, payloadSize)) return;
    }
    else
    {
        // 宣言サイズ・実サイズ・種類ごとの正しいサイズがすべて一致するものだけ扱う
        const size_t expectedSize = GetExpectedSize(header.type);
        if (expectedSize == 0 || header.packetSize != expectedSize || size != expectedSize) return;
    }

    TcpSession* owner = Authenticate(header, data, from, nowMs);
    if (owner == nullptr) return;

    // UDP が届いていれば生きている（TCP の再送待ちで誤って切断しないため）
    owner->Touch(nowMs);

    // ポートは NAT で変わりうるので、毎回最新の送り元を控える
    m_endpoints[header.clientId] = from;
    m_isEndpointActive[header.clientId] = true;

    switch (header.type)
    {
    case PacketType::Ping:      ReplyPing(data, size, from, nowMs);                   break;
    case PacketType::CarUpdate: RelayCarUpdate(*owner, data, size, nowMs);            break;
    case PacketType::Reliable:  HandleReliable(*owner, data, size, nowMs);            break;
    default:                    break;
    }
}

TcpSession* UdpRelay::Authenticate(const PacketHeader& header, const char* data, const sockaddr_in& from, uint64_t nowMs)
{
    // UDP のパケットはすべて、ヘッダーの直後にトークンがある（NetworkPacket.h で位置を固定している）
    uint32_t sessionToken = NO_SESSION_TOKEN;
    std::memcpy(&sessionToken, data + UDP_SESSION_TOKEN_OFFSET, sizeof(sessionToken));

    // UDP は送り元を偽れるので、入室時に TCP で本人にだけ渡したトークンと、TCP と同じ IP の両方を確かめる
    // （IP だけだと、同じ家や学校の回線にいる他人がこの ID を名乗れてしまう）
    TcpSession* owner = m_sessions.FindJoined(header.clientId);
    const char* rejectReason = nullptr;
    if (owner == nullptr)                                       rejectReason = "not joined";
    else if (sessionToken != owner->GetSessionToken())          rejectReason = "wrong session token";
    else if (owner->GetPeerIpV4() != from.sin_addr.s_addr) rejectReason = "IP address mismatch";

    if (rejectReason == nullptr) return owner;

    if (m_spoofLog.ShouldLog(nowMs))
    {
        std::cout << "[Security] Rejected UDP packet claiming client "
            << static_cast<int>(header.clientId) << " (" << rejectReason << ").\n";
    }
    return nullptr;
}

// ============================================================
// 種類ごとの処理（大きさは HandleDatagram で確かめてあるので、読み取りは必ず成功する）
// ============================================================
void UdpRelay::ReplyPing(const char* data, size_t size, const sockaddr_in& from, uint64_t nowMs)
{
    PacketPing ping;
    TryParsePacket(data, size, ping);

    // クライアントが送った時刻と受け取った時刻を並べ、その PC の時計の進む速さを測る
    m_clockMonitor.OnPing(ping.header.clientId, ping.clientTimeMs, nowMs);

    ping.serverTimeMs = static_cast<uint32_t>(nowMs);

    // サーバーから出すパケットにはトークンを載せない
    ping.sessionToken = NO_SESSION_TOKEN;

    m_sockets.SendDatagram(&ping, static_cast<int>(sizeof(ping)), from);
}

void UdpRelay::RelayCarUpdate(const TcpSession& sender, const char* data, size_t size, uint64_t nowMs)
{
    // 部屋にいない人（一覧を見ている人）の座標は、渡す相手がいない
    MatchRoom* room = m_rooms.FindRoom(sender.GetRoomId());
    if (room == nullptr) return;

    const uint8_t senderId = sender.GetId();
    PacketCarUpdate update;
    TryParsePacket(data, size, update);

    CarFlow& flow = m_carFlows[senderId];
    ++flow.received;
    flow.lastAgeMs = static_cast<int32_t>(static_cast<uint32_t>(nowMs) - update.sendTimeMs);
    LogCarFlows(nowMs);

    if (!m_stateValidator.ValidateCarUpdate(update, nowMs))
    {
        ++flow.movementRejected;
        if (m_cheatLog.ShouldLog(nowMs))
        {
            std::cout << "[Anti-Cheat] Rejected suspicious CarUpdate from client " << static_cast<int>(senderId) << ".\n";
        }
        return;
    }

    // 同じ物理で計算し直す。大きなずれが続いた人は、ずれが収まるまで中継しない
    // （他の人の画面ではその車が止まって見え、進行度も進まないので、改ざんしても順位は上がらない）。
    // 一度疑ったら、そのレースの間は戻さない（CarMotionVerifier::SUSPECTED_TIMES_TO_LOCK）
    if (!ObserveMotion(*room, update, nowMs))
    {
        ++flow.notRelayed;
        return;
    }

    // 進行度は未完走の順位付けと、ゴール報告の確認に使う（受信時刻も一緒に渡す）
    // 申告された進行度は、車の位置でコースを本当に走ったと確かめた分までしか認めない
    const CarStateValues values = DequantizeCarState(update.state);
    room->UpdatePosition(senderId, values.posX, values.posZ, nowMs);
    const float raceProgress = room->UpdateProgress(senderId, values.raceProgress, nowMs);

    if (raceProgress < values.raceProgress)
    {
        // 嘘の進行度を中継すると、ほかの人の画面で1位やゴール済みに見えてしまうので、認めた値に直して配る
        update.state.raceProgress = QuantizeRaceProgress(raceProgress);
        update.flags.isFinished = 0;

        if (m_cheatLog.ShouldLog(nowMs))
        {
            std::cout << "[Anti-Cheat] Client " << static_cast<int>(senderId)
                << " claimed more progress than the checkpoints it passed.\n";
        }
    }

    // アイテムの請求を確かめるため、「その状態を計算した時刻」と進行度を数秒分残す
    switch (m_trail.Record(senderId, update.sendTimeMs, raceProgress, nowMs))
    {
    case ProgressTrail::RecordResult::Recorded:   ++flow.recorded;   break;
    case ProgressTrail::RecordResult::TooOld:     ++flow.tooOld;     break;
    case ProgressTrail::RecordResult::TooFuture:  ++flow.tooFuture;  break;
    case ProgressTrail::RecordResult::OutOfOrder: ++flow.outOfOrder; break;
    case ProgressTrail::RecordResult::NotFinite:  break;
    }

    // トークンは本人とサーバーだけの秘密なので、消してから他の人へ中継する
    // （届いたバイト列をそのまま中継すると、他の人にトークンを配ってしまう）
    update.sessionToken = NO_SESSION_TOKEN;
    SendToRoomExcept(sender.GetRoomId(), &update, static_cast<int>(sizeof(update)), senderId);
}

void UdpRelay::HandleReliable(TcpSession& sender, const char* data, size_t size, uint64_t nowMs)
{
    PacketReliable head;
    size_t payloadOffset = 0;
    size_t payloadSize = 0;
    ParseReliablePacket(data, size, head, payloadOffset, payloadSize);

    const uint8_t senderId = sender.GetId();
    if (!m_reliable.OnReceive(senderId, head, nowMs)) return; // 確認だけ・重複

    // RUDP で受け付けるのは、レース中の落とせない知らせだけ（入室や部屋の出入りを UDP で送らせない）
    PacketHeader inner;
    TryParsePacket(data + payloadOffset, payloadSize, inner);
    if (!IsAllowedOverReliable(inner.type) || inner.clientId != senderId)
    {
        if (m_spoofLog.ShouldLog(nowMs))
        {
            std::cout << "[Security] Rejected RUDP message of type " << static_cast<int>(inner.type)
                << " from client " << static_cast<int>(senderId) << ".\n";
        }
        return;
    }

    // TCP で届いた時と同じ入口へ渡す（中身の大きさは、種類ごとの処理で確かめる）
    m_rooms.HandlePacket(sender, std::vector<char>(data + payloadOffset, data + payloadOffset + payloadSize), nowMs);
}

void UdpRelay::FlushReliable(uint64_t nowMs)
{
    m_reliable.CollectOutgoing(nowMs, m_reliableOut);
    for (const ReliableLinks::Outgoing& out : m_reliableOut)
    {
        // 送り先がまだ分からない人（UDP が1つも届いていない人）には送れない。確認が来ないので、後で送り直しになる
        if (!m_isEndpointActive[out.clientId]) continue;

        const ReliableChannel::Outgoing& datagram = out.datagram;
        PacketReliable head{};
        head.sequence = datagram.sequence;
        head.ack = datagram.ack;
        head.ackBits = datagram.ackBits;
        head.flags = static_cast<uint8_t>((datagram.hasMessage ? RELIABLE_HAS_MESSAGE : 0) | (datagram.hasAck ? RELIABLE_HAS_ACK : 0));

        // サーバーから出すパケットの送り主は 0、トークンは載せない（Ping と同じ）
        const std::vector<char> bytes = BuildReliablePacket(0, head, datagram.payload.data(), datagram.payload.size());
        m_sockets.SendDatagram(bytes.data(), static_cast<int>(bytes.size()), m_endpoints[out.clientId]);
    }
}

void UdpRelay::SendToRoomExcept(uint8_t roomId, const void* data, int size, uint8_t excludeId)
{
    for (const auto& session : m_sessions.GetAll())
    {
        if (!session->IsJoined() || session->ShouldClose() || session->GetRoomId() != roomId) continue;

        const uint8_t id = session->GetId();
        if (id != excludeId && m_isEndpointActive[id])
        {
            m_sockets.SendDatagram(data, size, m_endpoints[id]);
        }
    }
}

size_t UdpRelay::GetExpectedSize(PacketType type)
{
    switch (type)
    {
    case PacketType::CarUpdate: return sizeof(PacketCarUpdate);
    case PacketType::Ping:      return sizeof(PacketPing);
    default:                    return 0;
    }
}

// ============================================================
// 切断・ログ
// ============================================================
void UdpRelay::LogCarFlows(uint64_t nowMs)
{
    if (!m_carFlowLog.ShouldLog(nowMs)) return;

    // 届いたのに履歴に残らなかった分がある人だけ出す（正直に走っていれば、順番の入れ替わりがたまにあるくらい）
    for (size_t id = 0; id < m_carFlows.size(); ++id)
    {
        CarFlow& flow = m_carFlows[id];
        const int lost = flow.received - flow.recorded;
        if (flow.received > 0 && lost > flow.outOfOrder)
        {
            char text[320];
            std::snprintf(text, sizeof(text),
                "[Trail] Client %d (last ~1 s): received %d, recorded %d."
                " movement check rejected %d, not relayed (suspected) %d, state too old %d, state too far ahead %d, out of order %d."
                " last state age %d ms (negative = ahead of the server clock)",
                static_cast<int>(id), flow.received, flow.recorded,
                flow.movementRejected, flow.notRelayed, flow.tooOld, flow.tooFuture, flow.outOfOrder, static_cast<int>(flow.lastAgeMs));
            std::cout << text << "\n";
        }
        flow = CarFlow{};
    }
}

void UdpRelay::ForgetClient(uint8_t id)
{
    m_isEndpointActive[id] = false;
    m_carFlows[id] = CarFlow{};
    m_reliable.Forget(id);
    m_stateValidator.ResetClient(id);
    m_motion.ResetClient(id);
    m_clockMonitor.ResetClient(id);
    m_trail.Forget(id);
}

bool UdpRelay::ObserveMotion(const MatchRoom& room, const PacketCarUpdate& update, uint64_t nowMs)
{
    // 公式の性能で走る部屋だけ計算し直す（公式の値を渡さずに起動した部屋は、最初に入った人の性能が基準で、サーバーはその数字を知らない）
    static const uint32_t OFFICIAL_HASH = CarPhysicsCore::HashParams(OFFICIAL_CAR_PARAMS);
    const std::optional<uint32_t> roomHash = room.GetRequiredCarParamsHash();
    const CarPhysicsParams* params = (roomHash && *roomHash == OFFICIAL_HASH) ? &OFFICIAL_CAR_PARAMS : nullptr;

    std::array<uint8_t, MatchRoom::MAX_MEMBERS> mateIds{};
    size_t mateCount = 0;
    for (const MatchRoom::Member& member : room.GetMembers())
    {
        if (mateCount < mateIds.size()) mateIds[mateCount++] = member.id;
    }

    const CarMotionVerifier::Result result =
        m_motion.Observe(update, std::span<const uint8_t>(mateIds.data(), mateCount), params);

    if (result.IsLarge() && m_resimLog.ShouldLog(nowMs))
    {
        // 間のステップは起点の操作で計算したので、起点の操作 → 届いた操作 を並べる（どこで変わったかで原因が分かる）
        const CarInputState& from = result.anchorInput;
        const int accelNow = static_cast<int>(update.accelInput);
        const int turnNow = static_cast<int>(update.turnInput);
        char text[320];
        std::snprintf(text, sizeof(text),
            "[Resim] Client %d: large gap pos %.1f yaw %.2f deg vel %.2f over %d steps (%d ms)."
            " accel %d->%d turn %d->%d hb %d->%d boost %d->%d spin %d->%d road %d->%d",
            static_cast<int>(update.header.clientId), result.positionGap, result.yawGapDeg, result.velocityGap,
            result.steps, static_cast<int>(result.elapsedMs),
            static_cast<int>(EncodeInputAxis(from.accel)), accelNow,
            static_cast<int>(EncodeInputAxis(from.turn)), turnNow,
            from.handbrake ? 1 : 0, static_cast<int>(update.flags.isHandbrake),
            from.boost ? 1 : 0, static_cast<int>(update.flags.isBoosting),
            from.spin ? 1 : 0, static_cast<int>(update.flags.isSpinning),
            result.anchorOnRoad ? 1 : 0, static_cast<int>(update.flags.isOnRoad));
        std::cout << text << "\n";
    }

    // 申告を認めなかった分（持っていないダッシュ・道から離れているのに道の上）。計算し直しは認めた値で行ったので、嘘ならずれが貯まる
    if ((result.boostDenied || result.roadOverrides > 0) && m_resimLog.ShouldLog(nowMs))
    {
        char text[200];
        std::snprintf(text, sizeof(text), "[Resim] Client %d: %s%s (re-simulated with the server's values; gap pos %.1f vel %.2f)",
            static_cast<int>(update.header.clientId),
            result.boostDenied ? "boosting without a dash. " : "",
            (result.roadOverrides > 0) ? "road state differs from the course. " : "",
            result.positionGap, result.velocityGap);
        std::cout << text << "\n";
    }

    // 疑い始めた・やめた時は、間引かずに必ず出す（判定が変わるのは、境目に間を空けてあるので、たまにしか起きない）
    const char* format = nullptr;
    switch (result.transition)
    {
    case CarMotionVerifier::Transition::Suspected:
        format = "[Anti-Cheat] Client %d: car motion keeps differing from the car physics (suspicion %.1f). Not relaying its car until it matches again.";
        break;
    case CarMotionVerifier::Transition::Locked:
        format = "[Anti-Cheat] Client %d: car motion keeps differing from the car physics (suspicion %.1f). Not relaying its car for the rest of the race.";
        break;
    case CarMotionVerifier::Transition::Cleared:
        format = "[Anti-Cheat] Client %d: car motion matches the car physics again (suspicion %.1f). Relaying its car again.";
        break;
    default:
        break;
    }
    if (format != nullptr)
    {
        char text[200];
        std::snprintf(text, sizeof(text), format, static_cast<int>(update.header.clientId), result.suspicion);
        std::cout << text << "\n";
    }
    return !result.isSuspected;
}

void UdpRelay::LogClockRates(uint64_t nowMs)
{
    if (!m_clockLog.ShouldLog(nowMs)) return;

    for (const auto& session : m_sessions.GetAll())
    {
        if (!session->IsJoined() || session->ShouldClose()) continue;

        // 測り始めて間もない人は、まだ出さない（遅れの揺れで値がぶれるため）
        const std::optional<double> rateError = m_clockMonitor.GetRateError(session->GetId());
        if (!rateError) continue;

        // std::cout の書式（fixed など）は後のログにも残るので、文字列にしてから出す
        char text[128];
        if (std::abs(*rateError) > ClockRateMonitor::SUSPICIOUS_RATE)
        {
            std::snprintf(text, sizeof(text), "[Anti-Cheat] Client ID %d: clock runs %+.2f%%. Possible speed hack.",
                static_cast<int>(session->GetId()), *rateError * 100.0);
        }
        else
        {
            std::snprintf(text, sizeof(text), "[Clock] Client ID %d: clock rate %+.0f ppm.",
                static_cast<int>(session->GetId()), *rateError * 1000000.0);
        }
        std::cout << text << "\n";
    }
}