#include "Game/Replay/ReplayClock.h"

#include <algorithm>

void ReplayClock::Init(int32_t startMs, int32_t endMs)
{
    m_startMs = startMs;
    m_endMs = (std::max)(startMs, endMs);
    m_timeMs = startMs;
    m_isPaused = false;
    m_speedIndex = NORMAL_SPEED_INDEX;
}

void ReplayClock::Advance(float dtSec)
{
    if (m_isPaused) return;

    m_timeMs += static_cast<double>(dtSec) * 1000.0 * SPEEDS[m_speedIndex];

    // 最後まで来たら止める
    if (m_timeMs >= m_endMs)
    {
        m_timeMs = m_endMs;
        m_isPaused = true;
    }
}

void ReplayClock::PlayAtSlowest()
{
    m_speedIndex = 0;
    m_isPaused = false;
}

void ReplayClock::SpeedUp()
{
    SetSpeedIndex(m_speedIndex + 1);
}

void ReplayClock::SlowDown()
{
    SetSpeedIndex(m_speedIndex - 1);
}

void ReplayClock::SetSpeedIndex(int index)
{
    m_speedIndex = std::clamp(index, 0, SPEED_COUNT - 1);
}

void ReplayClock::SetNowMs(int32_t nowMs)
{
    m_timeMs = Clamp(nowMs);
}

int32_t ReplayClock::Clamp(int32_t timeMs) const
{
    return std::clamp(timeMs, m_startMs, m_endMs);
}