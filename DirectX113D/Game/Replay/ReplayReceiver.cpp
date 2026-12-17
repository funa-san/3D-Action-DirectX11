#include "Game/Replay/ReplayReceiver.h"

#include <algorithm>
#include <imgui.h>

void ReplayReceiver::Init(const std::vector<ReplayPacket>& packets, uint32_t goServerMs)
{
    m_packets = &packets;

    // 再生の時刻は GO からのミリ秒なので、GO のサーバー時刻を時差にすると、記録した時のサーバー時刻に戻る
    // （パケットの送信時刻はサーバー時計なので、届いた時の遅れを本編と同じ式で求められる）
    m_clock.SetFixedOffset(goServerMs);

    // パケットに出てくる人を部屋に入れる（部屋にいない人のパケットは、本編と同じく捨てられるため）
    m_carIds.clear();
    for (const ReplayPacket& recorded : packets)
    {
        const uint8_t id = recorded.packet.header.clientId;
        if (std::find(m_carIds.begin(), m_carIds.end(), id) != m_carIds.end()) continue;

        m_carIds.push_back(id);
        m_room.AddPlayer(id);
    }
    std::sort(m_carIds.begin(), m_carIds.end());

    Restart();
}

void ReplayReceiver::Restart()
{
    m_nextPacketIndex = 0;
    m_sync.Clear();
    m_deliveredCount = 0;
    m_droppedCount = 0;
}

void ReplayReceiver::Receive(int32_t nowMs, std::vector<RemoteCarState>& out)
{
    if (!m_packets) return;

    // 再生の時刻を、ローカル時計の値として使う（差で比べるので、GO より前の負の時刻もそのまま使える）
    const uint32_t nowLocalMs = static_cast<uint32_t>(nowMs);

    // 記録した時刻が来たパケットを「届いた」ことにする。悪い回線の再現は、本編の MultiplayerManager と同じ順で掛ける
    while (m_nextPacketIndex < m_packets->size()
        && (*m_packets)[m_nextPacketIndex].receivedMs <= nowMs)
    {
        const ReplayPacket& recorded = (*m_packets)[m_nextPacketIndex++];

        if (m_impairment.ShouldDropPacket())
        {
            ++m_droppedCount;
            continue;
        }

        // 反映するのは、基本の遅れと、足した遅れ（と揺れ）の後
        const uint32_t delayMs = static_cast<uint32_t>(m_baseDelayMs)
            + static_cast<uint32_t>(m_impairment.NextPacketDelay().count());
        m_sync.Enqueue(recorded.packet, static_cast<uint32_t>(recorded.receivedMs) + delayMs);
        ++m_deliveredCount;
    }

    // ここから先は本編と同じ（古いものを捨て、ゲームの型に直す）
    m_sync.TakeDueStates(nowLocalMs, m_clock, m_room, out);
}

PredictionErrorMeter::Conditions ReplayReceiver::GetConditions() const
{
    PredictionErrorMeter::Conditions conditions;
    conditions.simulatedLatencyMs = m_baseDelayMs + static_cast<int>(m_impairment.GetSimulatedLatency().count());
    conditions.simulatedDropRate = m_impairment.GetSimulatedDropRate();
    conditions.simulatedJitterMs = m_impairment.GetSimulatedJitterMs();
    return conditions;
}

void ReplayReceiver::DrawGUI()
{
    m_impairment.DrawImpairmentGUI();

    const size_t total = m_packets ? m_packets->size() : 0;
    ImGui::Text("記録したパケット: %d 個（車 %d 台分）", static_cast<int>(total), static_cast<int>(m_carIds.size()));
    ImGui::Text("流した: %d 個 ／ 足したロスで落とした: %d 個", m_deliveredCount, m_droppedCount);
    ImGui::Text("遅れて届き、捨てた古いパケット: %d 個", m_sync.GetStalePacketCount());
}