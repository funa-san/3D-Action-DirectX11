#include "UdpRelay.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <iostream>
#include <optional>

// ============================================================
// 受信
// ============================================================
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

    // 宣言サイズ・実サイズ・種類ごとの正しいサイズがすべて一致するものだけ扱う
    const size_t expectedSize = GetExpectedSize(header.type);
    if (expectedSize == 0 || header.packetSize != expectedSize || size != expectedSize) return;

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
    case PacketType::CarUpdate: RelayCarUpdate(header.clientId, data, size, nowMs); break;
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
    else if (owner->GetPeerIpV4() != from.sin_addr.S_un.S_addr) rejectReason = "IP address mismatch";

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

void UdpRelay::RelayCarUpdate(uint8_t senderId, const char* data, size_t size, uint64_t nowMs)
{
    PacketCarUpdate update;
    TryParsePacket(data, size, update);

    if (!m_stateValidator.ValidateCarUpdate(update, nowMs))
    {
        if (m_cheatLog.ShouldLog(nowMs))
        {
            std::cout << "[Anti-Cheat] Rejected suspicious CarUpdate from client " << static_cast<int>(senderId) << ".\n";
        }

        // 弾いたことも本人に返す（サーバーが見ている車は、最後に受け付けた位置で止まって見える）
        SendViewEcho(senderId, update, false, nowMs);
        return;
    }

    SendViewEcho(senderId, update, true, nowMs);

    // 進行度は未完走の順位付けと、ゴール報告の確認に使う（受信時刻も一緒に渡す）
    m_room.UpdateProgress(senderId, update.raceProgress, nowMs);

    // アイテムの請求を確かめるため、「その状態を計算した時刻」と進行度を数秒分残す
    m_trail.Record(senderId, update.sendTimeMs, update.raceProgress, nowMs);

    // トークンは本人とサーバーだけの秘密なので、消してから他の人へ中継する
    // （届いたバイト列をそのまま中継すると、他の人にトークンを配ってしまう）
    update.sessionToken = NO_SESSION_TOKEN;
    SendToAllExcept(&update, static_cast<int>(sizeof(update)), senderId);
}

void UdpRelay::SendViewEcho(uint8_t senderId, const PacketCarUpdate& update, bool isAccepted, uint64_t nowMs)
{
    const std::optional<PacketServerEcho> echo = m_viewEcho.OnCarUpdate(update, isAccepted, nowMs);
    if (!echo) return;

    m_sockets.SendDatagram(&*echo, static_cast<int>(sizeof(*echo)), m_endpoints[senderId]);
}


void UdpRelay::SendToAllExcept(const void* data, int size, uint8_t excludeId)
{
    for (int id = 0; id < MAX_PLAYERS; ++id)
    {
        if (m_isEndpointActive[id] && id != excludeId)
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
void UdpRelay::ForgetClient(uint8_t id)
{
    m_isEndpointActive[id] = false;
    m_stateValidator.ResetClient(id);
    m_clockMonitor.ResetClient(id);
    m_trail.Forget(id);
    m_viewEcho.Forget(id);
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