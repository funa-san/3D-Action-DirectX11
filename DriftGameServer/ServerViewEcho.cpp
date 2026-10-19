#include "ServerViewEcho.h"

std::optional<PacketServerEcho> ServerViewEcho::OnCarUpdate(const PacketCarUpdate& update, bool isAccepted, uint64_t nowMs)
{
    ClientEcho& client = m_clients[update.header.clientId];

    if (isAccepted)
    {
        client.held = update;
        client.heldReceivedMs = static_cast<uint32_t>(nowMs);
        client.hasHeld = true;
    }

    // まだ何も受け付けていなければ、サーバーが見ている車は無い
    if (!client.hasHeld) return std::nullopt;

    // 受け付けた／弾いたが変わった時はすぐ、それ以外は間隔を空けて返す
    const bool isChanged = !client.hasSent || (isAccepted != client.lastSentAccepted);
    if (!isChanged && nowMs - client.lastSentMs < ECHO_INTERVAL_MS) return std::nullopt;

    client.hasSent = true;
    client.lastSentAccepted = isAccepted;
    client.lastSentMs = nowMs;

    PacketServerEcho echo{};
    echo.header = MakeHeader<PacketServerEcho>(PacketType::ServerEcho, update.header.clientId);
    echo.sessionToken = NO_SESSION_TOKEN; // サーバーから出すパケットにはトークンを載せない
    echo.sequence = client.held.sequence;
    echo.sendTimeMs = client.held.sendTimeMs;
    echo.receivedServerMs = client.heldReceivedMs;
    echo.posX = client.held.posX;
    echo.posY = client.held.posY;
    echo.posZ = client.held.posZ;
    echo.rotX = client.held.rotX;
    echo.rotY = client.held.rotY;
    echo.rotZ = client.held.rotZ;
    echo.isLastAccepted = isAccepted ? 1 : 0;
    return echo;
}

void ServerViewEcho::Forget(uint8_t id)
{
    m_clients[id] = ClientEcho{};
}