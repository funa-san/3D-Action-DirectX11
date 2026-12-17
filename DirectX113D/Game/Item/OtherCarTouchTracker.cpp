#include "Game/Item/OtherCarTouchTracker.h"

#include <cmath>

void OtherCarTouchTracker::Reset()
{
    m_records.clear();
}

void OtherCarTouchTracker::OnItemWon(uint8_t id)
{
    m_records[id].isHolding = true;
}

void OtherCarTouchTracker::OnItemUsed(uint8_t id)
{
    const auto it = m_records.find(id);
    if (it != m_records.end()) it->second.isHolding = false;
}

void OtherCarTouchTracker::Update(const std::vector<OtherCarSample>& cars, std::vector<OtherCarMove>& out)
{
    out.clear();
    for (auto& [id, record] : m_records) record.seenThisFrame = false;

    for (const OtherCarSample& car : cars)
    {
        const auto [it, isNew] = m_records.try_emplace(car.id);
        Record& record = it->second;
        record.seenThisFrame = true;

        // ダッシュを始めたら、持っていたアイテムを使った
        if (car.isBoosting) record.isHolding = false;

        // 初めて見た車は、前の位置が無いので線分を作れない
        const bool hadPosition = !isNew;
        const DirectX::XMFLOAT2 from = record.lastPos;
        record.lastPos = car.pos;
        if (!hadPosition || !car.canTouch || record.isHolding) continue;

        // 瞬間移動した車は、その間の道を通っていない
        if (std::hypot(car.pos.x - from.x, car.pos.y - from.y) > MAX_MOVE_PER_FRAME) continue;

        out.push_back(OtherCarMove{ car.id, from, car.pos });
    }

    // いなくなった車の記録は捨てる（同じ ID で入り直した人を、前の人の位置からつながないように）
    std::erase_if(m_records, [](const auto& entry) { return !entry.second.seenThisFrame; });
}

bool OtherCarTouchTracker::IsHolding(uint8_t id) const
{
    const auto it = m_records.find(id);
    return it != m_records.end() && it->second.isHolding;
}
