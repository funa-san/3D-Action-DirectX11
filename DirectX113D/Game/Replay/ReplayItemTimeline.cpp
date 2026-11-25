#include "Game/Replay/ReplayItemTimeline.h"
#include "Game/Item/ItemSlot.h"

#include <cstdio>
#include <optional>
#include <utility>

void ReplayItemTimeline::Init(const std::vector<ReplayItemEvent>& events, uint8_t myClientId)
{
    m_events = events;
    m_rows.clear();
    m_rows.reserve(m_events.size());
    m_myTakeCount = 0;
    m_decidedByTimeCount = 0;

    // 自分が触れた時刻を覚えておき、確定までにかかった時間を出す
    std::array<std::optional<int32_t>, ITEM_BOX_COUNT> touchMs{};
    for (const ReplayItemEvent& itemEvent : m_events)
    {
        const int boxId = static_cast<int>(itemEvent.boxId);
        char text[160];
        if (itemEvent.type == ReplayItemEventType::Touch)
        {
            touchMs[itemEvent.boxId] = itemEvent.timeMs;
            snprintf(text, sizeof(text), "箱 %d に触れた（自分）", boxId);
        }
        else if (itemEvent.winnerId == NO_ITEM_WINNER)
        {
            snprintf(text, sizeof(text), "箱 %d：受け付けられなかった", boxId);
        }
        else if (itemEvent.winnerId == myClientId && touchMs[itemEvent.boxId])
        {
            snprintf(text, sizeof(text), "箱 %d：自分が取った（触れてから %d ms で確定）",
                boxId, itemEvent.timeMs - *touchMs[itemEvent.boxId]);
        }
        else if (itemEvent.winnerId == myClientId)
        {
            snprintf(text, sizeof(text), "箱 %d：自分が取った", boxId);
        }
        else
        {
            snprintf(text, sizeof(text), "箱 %d：ID %d が取った", boxId, static_cast<int>(itemEvent.winnerId));
        }

        Row row;
        row.timeMs = itemEvent.timeMs;
        row.text = text;

        if (itemEvent.type == ReplayItemEventType::Result)
        {
            touchMs[itemEvent.boxId].reset();
            if (itemEvent.winnerId == myClientId) ++m_myTakeCount;

            if (IsDecidedByTime(itemEvent))
            {
                char note[64];
                snprintf(note, sizeof(note), "　届いた順なら ID %d", static_cast<int>(itemEvent.firstArrivedId));
                row.text += note;
                row.isDecidedByTime = true;
                ++m_decidedByTimeCount;
            }
        }
        m_rows.push_back(std::move(row));
    }
}

ReplayItemTimeline::BoxViews ReplayItemTimeline::ComputeBoxes(int32_t nowMs) const
{
    // 全部の箱が出ている状態から、今までの出来事を順に当てる
    BoxViews boxes{};
    std::array<std::optional<int32_t>, ITEM_BOX_COUNT> pendingSinceMs{};
    for (const ReplayItemEvent& itemEvent : m_events)
    {
        if (itemEvent.timeMs > nowMs) continue;

        BoxView& box = boxes[itemEvent.boxId];
        if (itemEvent.type == ReplayItemEventType::Touch)
        {
            box.state = BoxState::Pending;
            pendingSinceMs[itemEvent.boxId] = itemEvent.timeMs;
            continue;
        }

        pendingSinceMs[itemEvent.boxId].reset();
        if (itemEvent.winnerId == NO_ITEM_WINNER)
        {
            box.state = BoxState::Available;
        }
        else
        {
            box.state = BoxState::Taken;
            box.respawnMs = itemEvent.respawnMs;
        }
    }

    for (uint8_t boxId = 0; boxId < ITEM_BOX_COUNT; ++boxId)
    {
        BoxView& box = boxes[boxId];

        // ゲームの時と同じく、結果が来ないまま時間切れになった箱は出し直す
        if (pendingSinceMs[boxId] && nowMs - *pendingSinceMs[boxId] >= static_cast<int32_t>(ItemSlot::CLAIM_TIMEOUT_MS))
        {
            box.state = BoxState::Available;
        }

        // 戻る時刻が来た箱は出す
        if (box.state == BoxState::Taken && nowMs >= box.respawnMs)
        {
            box.state = BoxState::Available;
        }
    }
    return boxes;
}

bool ReplayItemTimeline::IsDecidedByTime(const ReplayItemEvent& itemEvent)
{
    return itemEvent.type == ReplayItemEventType::Result &&
        itemEvent.winnerId != NO_ITEM_WINNER && itemEvent.firstArrivedId != NO_ITEM_WINNER &&
        itemEvent.firstArrivedId != itemEvent.winnerId;
}