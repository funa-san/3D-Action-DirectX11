#include "ClockSync.h"
#include "NetworkPacket.h"

void ClockSync::Reset()
{
    m_sampleCount = 0;
    m_nextIndex = 0;
    m_offsetMs = 0;
    m_bestRttMs = 0;
}

void ClockSync::AddSample(const PacketPing& ping, uint32_t receivedLocalMs)
{
    const uint32_t rttMs = receivedLocalMs - ping.clientTimeMs;
    if (rttMs > MAX_VALID_RTT_MS) return;

    // 往復の真ん中でサーバーが受け取ったとみなす
    const uint32_t midpointLocalMs = ping.clientTimeMs + rttMs / 2;

    m_samples[m_nextIndex] = { ping.serverTimeMs - midpointLocalMs, rttMs };
    m_nextIndex = (m_nextIndex + 1) % SAMPLE_COUNT;
    if (m_sampleCount < SAMPLE_COUNT) m_sampleCount++;

    SelectBestSample();
}

uint32_t ClockSync::GetPingIntervalMs() const
{
    return (m_sampleCount < SAMPLE_COUNT) ? FAST_PING_INTERVAL_MS : PING_INTERVAL_MS;
}

void ClockSync::SelectBestSample()
{
    // 行きと帰りの遅延が偏るほど誤差が出る。RTTが最小のものが最も偏りが小さい
    const Sample* best = &m_samples[0];
    for (int i = 1; i < m_sampleCount; ++i)
    {
        if (m_samples[i].rttMs < best->rttMs) best = &m_samples[i];
    }

    m_offsetMs = best->offsetMs;
    m_bestRttMs = best->rttMs;
}