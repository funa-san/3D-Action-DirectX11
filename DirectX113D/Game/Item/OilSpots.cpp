#include "Game/Item/OilSpots.h"
#include "ItemRules.h"

#include <algorithm>
#include <cmath>

void OilSpots::AddOwn(uint8_t myId, uint8_t placeSeq, const DirectX::XMFLOAT3& pos, uint32_t placeLocalMs)
{
    OilSpot spot;
    spot.ownerId = myId;
    spot.placeSeq = placeSeq;
    spot.pos = pos;
    spot.appearLocalMs = placeLocalMs;

    // サーバーの返事が来るまでの仮の時刻（サーバーも同じ決まりで、置いた時刻から数える）
    spot.activeLocalMs = placeLocalMs + OIL_ARM_MS;
    spot.expireLocalMs = spot.activeLocalMs + OIL_LIFETIME_MS;
    m_spots.push_back(spot);
}

void OilSpots::Apply(const OilPlacement& placement, uint8_t myId, uint32_t nowLocalMs)
{
    // 同じ番号がもうあれば、2回目の知らせなので何もしない
    const auto sameId = [&](const OilSpot& spot) { return spot.oilId && *spot.oilId == placement.oilId; };
    if (std::any_of(m_spots.begin(), m_spots.end(), sameId)) return;

    // 自分が置いて先に出していたものなら、番号と時刻をサーバーのものにそろえる（場所と広がる演出はそのまま）
    if (placement.ownerId == myId)
    {
        for (OilSpot& spot : m_spots)
        {
            if (spot.oilId || spot.ownerId != myId || spot.placeSeq != placement.placeSeq) continue;
            spot.oilId = placement.oilId;
            spot.activeLocalMs = placement.activeLocalMs;
            spot.expireLocalMs = placement.expireLocalMs;
            return;
        }
    }

    // ほかの人のオイル（または、先に出したものが見つからない自分のオイル）は、届いた時から広がり始める
    OilSpot spot;
    spot.oilId = placement.oilId;
    spot.ownerId = placement.ownerId;
    spot.placeSeq = placement.placeSeq;
    spot.pos = placement.pos;
    spot.appearLocalMs = nowLocalMs;
    spot.activeLocalMs = placement.activeLocalMs;
    spot.expireLocalMs = placement.expireLocalMs;
    m_spots.push_back(spot);
}

std::optional<OilHit> OilSpots::FindHit(float posX, float posZ, uint32_t timeLocalMs)
{
    for (OilSpot& spot : m_spots)
    {
        if (spot.hasHitMe) continue;

        // 効いている間だけ（広がっている途中・消えた後は踏んでも滑らない）
        if (!IsAtOrAfter(timeLocalMs, spot.activeLocalMs) || IsAtOrAfter(timeLocalMs, spot.expireLocalMs)) continue;

        if (std::hypot(posX - spot.pos.x, posZ - spot.pos.z) > OIL_HIT_DISTANCE) continue;

        spot.hasHitMe = true;
        return OilHit{ spot.oilId, spot.ownerId };
    }
    return std::nullopt;
}

void OilSpots::RemoveExpired(uint32_t nowLocalMs)
{
    std::erase_if(m_spots, [nowLocalMs](const OilSpot& spot) { return IsAtOrAfter(nowLocalMs, spot.expireLocalMs); });
}

std::optional<uint8_t> OilSpots::FindOwner(uint16_t oilId) const
{
    for (const OilSpot& spot : m_spots)
    {
        if (spot.oilId && *spot.oilId == oilId) return spot.ownerId;
    }
    return std::nullopt;
}
