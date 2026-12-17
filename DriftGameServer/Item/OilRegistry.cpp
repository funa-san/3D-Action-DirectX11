#include "Item/OilRegistry.h"

#include <algorithm>

void OilRegistry::Reset()
{
    m_held.clear();
    m_oils.clear();
}

ItemKind OilRegistry::GiveItem(uint8_t clientId)
{
    std::uniform_int_distribution<int> percent(0, 99);
    const ItemKind kind = (percent(m_dice) < OIL_CHANCE_PERCENT) ? ItemKind::Oil : ItemKind::Dash;
    m_held[clientId] = kind;
    return kind;
}

std::optional<OilRecord> OilRegistry::Place(uint8_t ownerId, uint32_t placeMs, uint32_t nowMs)
{
    // オイルを持っていない人は置けない（持ち物は1つなので、置いたら無くなる）
    const auto held = m_held.find(ownerId);
    if (held == m_held.end() || held->second != ItemKind::Oil) return std::nullopt;
    m_held.erase(held);

    // 置いた時刻は、受け取った時刻から ITEM_MAX_CLAIM_AGE_MS 前まで（アイテムの請求と同じ）。未来の時刻は今にする
    // （置いた時刻を古く偽ると、置いた瞬間から効いてしまうため）
    uint32_t placedAt = placeMs;
    if (!IsAtOrAfter(nowMs, placedAt)) placedAt = nowMs;
    else if (static_cast<uint32_t>(nowMs - placedAt) > ITEM_MAX_CLAIM_AGE_MS) placedAt = nowMs - ITEM_MAX_CLAIM_AGE_MS;

    OilRecord oil;
    oil.oilId = m_nextOilId++;
    if (m_nextOilId == 0) m_nextOilId = 1; // 0 は使わない（一周しても、同時にある番号とはまず重ならない）
    oil.ownerId = ownerId;
    oil.activeMs = placedAt + OIL_ARM_MS;
    oil.expireMs = oil.activeMs + OIL_LIFETIME_MS;
    m_oils.push_back(oil);
    return oil;
}

OilHitStatus OilRegistry::Hit(uint8_t victimId, uint16_t oilId, uint32_t hitMs)
{
    const auto it = std::find_if(m_oils.begin(), m_oils.end(), [oilId](const OilRecord& oil) { return oil.oilId == oilId; });
    if (it == m_oils.end()) return OilHitStatus::UnknownOil;

    // 時計合わせの誤差の分だけ、効いている間の前後を広げて認める
    const uint32_t from = it->activeMs - OIL_HIT_TIME_TOLERANCE_MS;
    const uint32_t to = it->expireMs + OIL_HIT_TIME_TOLERANCE_MS;
    if (!IsAtOrAfter(hitMs, from) || IsAtOrAfter(hitMs, to)) return OilHitStatus::NotActive;

    if (std::find(it->hitBy.begin(), it->hitBy.end(), victimId) != it->hitBy.end()) return OilHitStatus::AlreadyHit;
    it->hitBy.push_back(victimId);
    return OilHitStatus::Accepted;
}

void OilRegistry::RemoveExpired(uint32_t nowMs)
{
    // 消えた直前に踏んだ知らせは、遅れて届くことがあるので、申告の遅れの上限だけ待ってから消す
    std::erase_if(m_oils, [nowMs](const OilRecord& oil)
        {
            return IsAtOrAfter(nowMs, oil.expireMs + OIL_HIT_TIME_TOLERANCE_MS + ITEM_MAX_CLAIM_AGE_MS);
        });
}

std::optional<ItemKind> OilRegistry::GetHeld(uint8_t clientId) const
{
    const auto it = m_held.find(clientId);
    if (it == m_held.end()) return std::nullopt;
    return it->second;
}
