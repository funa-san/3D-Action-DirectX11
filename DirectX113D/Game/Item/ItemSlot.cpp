#include "Game/Item/ItemSlot.h"

#include <algorithm>

void ItemSlot::Reset()
{
    m_state = ItemSlotState::Empty;
    m_isConfirmed = false;
}

void ItemSlot::BeginPickup(uint8_t boxId, uint32_t touchLocalMs)
{
    if (!CanPickUp()) return;

    m_state = ItemSlotState::Picking;
    m_boxId = boxId;
    m_pickupStartMs = touchLocalMs;
    m_isConfirmed = false;
}

void ItemSlot::Confirm(uint8_t boxId, ItemKind kind)
{
    if (m_state != ItemSlotState::Picking || boxId != m_boxId) return;
    m_kind = kind;

    // すぐには持ち物に入れない（ゲージが終わるまで待つ。Update で入れる）
    m_isConfirmed = true;
}

void ItemSlot::Cancel(uint8_t boxId, bool takenByOther, uint32_t nowLocalMs)
{
    if (m_state != ItemSlotState::Picking || boxId != m_boxId) return;

    m_isConfirmed = false;
    if (takenByOther)
    {
        m_state = ItemSlotState::Lost;
        m_lostStartMs = nowLocalMs;
    }
    else
    {
        m_state = ItemSlotState::Empty;
    }
}

std::optional<uint8_t> ItemSlot::Update(uint32_t nowLocalMs)
{
    switch (m_state)
    {
    case ItemSlotState::Picking:
    {
        const uint32_t elapsedMs = Elapsed(m_pickupStartMs, nowLocalMs);

        // 確定していて、ゲージも見せ終わったら持ち物に入れる
        if (m_isConfirmed && elapsedMs >= PICKUP_SHOW_MS)
        {
            m_state = ItemSlotState::Holding;
            return std::nullopt;
        }

        // 確定がいつまでも来なければあきらめる（箱はシーンに出し直してもらう）
        if (!m_isConfirmed && elapsedMs >= CLAIM_TIMEOUT_MS)
        {
            m_state = ItemSlotState::Empty;
            return m_boxId;
        }
        return std::nullopt;
    }

    case ItemSlotState::Lost:
        if (Elapsed(m_lostStartMs, nowLocalMs) >= LOST_SHOW_MS) m_state = ItemSlotState::Empty;
        return std::nullopt;

    default:
        return std::nullopt;
    }
}

std::optional<ItemKind> ItemSlot::TryUse()
{
    if (m_state != ItemSlotState::Holding) return std::nullopt;

    m_state = ItemSlotState::Empty;
    return m_kind;
}

std::optional<uint8_t> ItemSlot::GetPickingBox() const
{
    if (m_state != ItemSlotState::Picking) return std::nullopt;
    return m_boxId;
}

float ItemSlot::GetPickupRate(uint32_t nowLocalMs) const
{
    if (m_state != ItemSlotState::Picking) return 0.0f;
    return std::clamp(static_cast<float>(Elapsed(m_pickupStartMs, nowLocalMs)) / static_cast<float>(PICKUP_SHOW_MS), 0.0f, 1.0f);
}

uint32_t ItemSlot::Elapsed(uint32_t fromMs, uint32_t nowMs)
{
    const int32_t diffMs = static_cast<int32_t>(nowMs - fromMs);
    return diffMs > 0 ? static_cast<uint32_t>(diffMs) : 0;
}
