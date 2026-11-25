#include "Network/Session/ClockSync.h"
#include "NetworkPacket.h"

#include <algorithm>
#include <cstdlib>

void ClockSync::Reset()
{
    m_sampleCount = 0;
    m_nextIndex = 0;
    m_offsetMs = 0;
    m_targetOffsetMs = 0;
    m_bestRttMs = 0;
    m_slewBudgetMs = 0.0f;
    m_maxTargetJumpMs = 0;
}

void ClockSync::SetFixedOffset(uint32_t offsetMs)
{
    Reset();

    // RTT 0 のサンプルが1つだけある状態にする（IsSynced が true になり、寄せる量も 0 になる）
    m_samples[0] = { offsetMs, 0 };
    m_sampleCount = 1;
    m_nextIndex = 1;
    m_offsetMs = offsetMs;
    m_targetOffsetMs = offsetMs;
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

void ClockSync::Update(uint32_t nowLocalMs)
{
    const uint32_t elapsedMs = nowLocalMs - m_lastUpdateMs;
    m_lastUpdateMs = nowLocalMs;
    if (!IsSynced()) return;

    const int32_t remainingMs = static_cast<int32_t>(m_targetOffsetMs - m_offsetMs);
    if (remainingMs == 0)
    {
        m_slewBudgetMs = 0.0f;
        return;
    }

    // 経過時間に応じて寄せてよい量を貯め、1ms 単位で寄せる（止まっていた後に一気に寄せないよう、1秒分までにする）
    m_slewBudgetMs += SLEW_MS_PER_SEC * static_cast<float>(std::min(elapsedMs, 1000u)) / 1000.0f;
    const int32_t allowedMs = static_cast<int32_t>(m_slewBudgetMs);
    if (allowedMs <= 0) return;

    const int32_t stepMs = std::clamp(remainingMs, -allowedMs, allowedMs);
    m_offsetMs += static_cast<uint32_t>(stepMs);
    m_slewBudgetMs -= static_cast<float>(std::abs(stepMs));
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

    const uint32_t previousTargetMs = m_targetOffsetMs;
    m_targetOffsetMs = best->offsetMs;
    m_bestRttMs = best->rttMs;

    // 最初のサンプルと、大きく離れた時は、寄せずにすぐ合わせる
    const int32_t remainingMs = static_cast<int32_t>(m_targetOffsetMs - m_offsetMs);
    if (m_sampleCount == 1 || std::abs(remainingMs) > SNAP_THRESHOLD_MS)
    {
        m_offsetMs = m_targetOffsetMs;
        m_slewBudgetMs = 0.0f;
        return;
    }

    // 求めた時差が一度に飛んだ量を残す（寄せなければ、この分だけ他車の先読みの時間が一気に変わっていた）
    const int32_t jumpMs = std::abs(static_cast<int32_t>(m_targetOffsetMs - previousTargetMs));
    m_maxTargetJumpMs = std::max(m_maxTargetJumpMs, jumpMs);
}