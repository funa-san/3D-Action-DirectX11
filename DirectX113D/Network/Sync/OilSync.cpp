#include "Network/Sync/OilSync.h"
#include "Network/Session/ClockSync.h"

namespace OilSync
{
    PacketOilPlace MakePlace(uint8_t myId, uint8_t placeSeq, const DirectX::XMFLOAT3& pos, uint32_t placeLocalMs, const ClockSync& clock)
    {
        PacketOilPlace packet{};
        packet.header = MakeHeader<PacketOilPlace>(PacketType::OilPlace, myId);
        packet.placeSeq = placeSeq;

        // 位置は車の座標と同じ目盛りにする（1目盛りは車の長さの 1/280。オイルの半径 150 には十分細かい）
        packet.posX = QuantizeToInt16(pos.x, CAR_POSITION_STEP);
        packet.posY = QuantizeToInt16(pos.y, CAR_HEIGHT_STEP);
        packet.posZ = QuantizeToInt16(pos.z, CAR_POSITION_STEP);
        packet.placeServerMs = clock.ToServerMs(placeLocalMs);
        return packet;
    }

    OilPlacement ToPlacement(const PacketOilPlaced& packet, const ClockSync& clock)
    {
        OilPlacement placement;
        placement.oilId = packet.oilId;
        placement.ownerId = packet.header.clientId;
        placement.placeSeq = packet.placeSeq;
        placement.pos = {
            DequantizeFromInt16(packet.posX, CAR_POSITION_STEP),
            DequantizeFromInt16(packet.posY, CAR_HEIGHT_STEP),
            DequantizeFromInt16(packet.posZ, CAR_POSITION_STEP) };
        placement.activeLocalMs = clock.ToLocalMsUnsmoothed(packet.activeServerMs);
        placement.expireLocalMs = clock.ToLocalMsUnsmoothed(packet.expireServerMs);
        return placement;
    }

    PacketOilHit MakeHit(uint8_t myId, uint16_t oilId, uint32_t hitLocalMs, const ClockSync& clock)
    {
        PacketOilHit packet{};
        packet.header = MakeHeader<PacketOilHit>(PacketType::OilHit, myId);
        packet.oilId = oilId;
        packet.hitServerMs = clock.ToServerMs(hitLocalMs);
        return packet;
    }
}
