#include "Support/TestHelpers.h"

PacketCarUpdate TestHelpers::MakeCarUpdate(uint8_t clientId, float x, float z, float velX, float velZ)
{
    PacketCarUpdate packet{};
    packet.header = MakeHeader<PacketCarUpdate>(PacketType::CarUpdate, clientId);

    CarStateValues values;
    values.posX = x;
    values.posZ = z;
    values.velX = velX;
    values.velZ = velZ;
    packet.state = QuantizeCarState(values);
    return packet;
}

PacketPing TestHelpers::MakePingReply(uint32_t clientSendMs, uint32_t serverMs)
{
    PacketPing ping{};
    ping.header = MakeHeader<PacketPing>(PacketType::Ping, 1);
    ping.clientTimeMs = clientSendMs;
    ping.serverTimeMs = serverMs;
    return ping;
}
