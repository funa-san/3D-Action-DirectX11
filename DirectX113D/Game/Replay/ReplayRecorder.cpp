#include "Game/Replay/ReplayRecorder.h"

#include <algorithm>

namespace
{
    /// @brief 端末の時計の値を、GO からの時刻に直す（時計は一周するので差で求める。GO より前は負）
    int32_t ToGoRelativeMs(uint32_t localMs, uint32_t goLocalMs)
    {
        return static_cast<int32_t>(localMs - goLocalMs);
    }
}

void ReplayRecorder::Begin(uint8_t myClientId, uint32_t carParamsHash)
{
    m_myClientId = myClientId;
    m_carParamsHash = carParamsHash;
    m_hasGoTime = false;
    m_goLocalMs = 0;
    m_goServerMs = 0;
    m_rttMs = 0;
    m_frames.clear();
    m_packets.clear();
    m_sentPackets.clear();
    m_itemEvents.clear();
    m_nextSentSequence = 1;
}

void ReplayRecorder::SetGoTime(uint32_t goLocalMs, uint32_t goServerMs, uint32_t rttMs)
{
    if (m_hasGoTime) return;

    m_hasGoTime = true;
    m_goLocalMs = goLocalMs;
    m_goServerMs = goServerMs;
    m_rttMs = rttMs;
}

void ReplayRecorder::RecordLocalStep(uint32_t stepTimeMs, const TransformData& pose, float velX, float velZ, const CarInputState& input)
{
    if (m_frames.size() >= MAX_FRAMES) return;

    LocalFrame local;
    local.timeMs = stepTimeMs;
    local.frame.posX = pose.posX;
    local.frame.posY = pose.posY;
    local.frame.posZ = pose.posZ;
    local.frame.rotX = pose.rotX;
    local.frame.rotY = pose.rotY;
    local.frame.rotZ = pose.rotZ;
    local.frame.velX = velX;
    local.frame.velZ = velZ;
    local.frame.turn = input.turn;
    local.frame.handbrake = input.handbrake;
    m_frames.push_back(local);
}

void ReplayRecorder::RecordPackets(const std::vector<CapturedCarPacket>& packets)
{
    for (const CapturedCarPacket& packet : packets)
    {
        if (m_packets.size() >= MAX_PACKETS) return;
        m_packets.push_back(packet);
    }
}

void ReplayRecorder::RecordSentPackets(const std::vector<SentCarPacket>& packets)
{
    for (const SentCarPacket& sent : packets)
    {
        if (m_sentPackets.size() >= MAX_SENT_PACKETS) return;

        // 本物の連番は、送る直前に通信の部品が付けるので、ここには入っていない
        // 受け手は連番で古いパケットを捨てるので、送った順に番号を振り直す（順番は本物と同じになる）
        SentCarPacket record = sent;
        record.packet.sequence = m_nextSentSequence++;
        m_sentPackets.push_back(record);
    }
}

void ReplayRecorder::SubscribeItemEvents(ItemEventQueue& events)
{
    // 知らせは時刻を持っているので、フレームの後半にまとめて受け取っても、残す時刻は触れた・決まった瞬間のまま
    events.Subscribe<ItemBoxTouched>([this](const ItemBoxTouched& e) { RecordItemTouch(e.boxId, e.touchLocalMs); });
    events.Subscribe<ItemOutcomeDecided>([this](const ItemOutcomeDecided& e) { RecordItemResult(e.outcome, e.decidedLocalMs); });
}

void ReplayRecorder::RecordItemTouch(uint8_t boxId, uint32_t touchLocalMs)
{
    if (m_itemEvents.size() >= MAX_ITEM_EVENTS) return;

    LocalItemEvent local;
    local.timeMs = touchLocalMs;
    local.itemEvent.type = ReplayItemEventType::Touch;
    local.itemEvent.boxId = boxId;
    m_itemEvents.push_back(local);
}

void ReplayRecorder::RecordItemResult(const ItemOutcome& outcome, uint32_t receivedLocalMs)
{
    if (m_itemEvents.size() >= MAX_ITEM_EVENTS) return;

    LocalItemEvent local;
    local.timeMs = receivedLocalMs;
    local.respawnLocalMs = outcome.respawnLocalMs;
    local.itemEvent.type = ReplayItemEventType::Result;
    local.itemEvent.boxId = outcome.boxId;
    local.itemEvent.winnerId = outcome.winnerId.value_or(NO_ITEM_WINNER);
    local.itemEvent.firstArrivedId = outcome.firstArrivedId;
    m_itemEvents.push_back(local);
}


std::optional<ReplayData> ReplayRecorder::BuildData() const
{
    // GO が決まる前に抜けた時は、時刻の基準がないので残さない
    if (!m_hasGoTime) return std::nullopt;

    ReplayData data;
    data.myClientId = m_myClientId;
    data.goServerMs = m_goServerMs;
    data.carParamsHash = m_carParamsHash;
    data.rttMs = m_rttMs;

    data.localFrames.reserve(m_frames.size());
    for (const LocalFrame& local : m_frames)
    {
        ReplayCarFrame frame = local.frame;
        frame.timeMs = ToGoRelativeMs(local.timeMs, m_goLocalMs);
        data.localFrames.push_back(frame);
    }

    data.packets.reserve(m_packets.size());
    for (const CapturedCarPacket& captured : m_packets)
    {
        data.packets.push_back({ ToGoRelativeMs(captured.receivedLocalMs, m_goLocalMs), captured.packet });
    }

    data.sentPackets.reserve(m_sentPackets.size());
    for (const SentCarPacket& sent : m_sentPackets)
    {
        data.sentPackets.push_back({ ToGoRelativeMs(sent.sentLocalMs, m_goLocalMs), sent.packet });
    }

    data.itemEvents.reserve(m_itemEvents.size());
    for (const LocalItemEvent& local : m_itemEvents)
    {
        ReplayItemEvent itemEvent = local.itemEvent;
        itemEvent.timeMs = ToGoRelativeMs(local.timeMs, m_goLocalMs);
        if (itemEvent.type == ReplayItemEventType::Result)
        {
            itemEvent.respawnMs = ToGoRelativeMs(local.respawnLocalMs, m_goLocalMs);
        }
        data.itemEvents.push_back(itemEvent);
    }

    // 結果は物理の前、触れたのは物理の中で残すので、同じフレームの中では順番が時刻と逆になることがある。時刻の順に並べ直す
    std::stable_sort(data.itemEvents.begin(), data.itemEvents.end(),
        [](const ReplayItemEvent& a, const ReplayItemEvent& b) { return a.timeMs < b.timeMs; });
    return data;
}