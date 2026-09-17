#include "FixedStepTimer.h"

#include <algorithm>

int FixedStepTimer::Advance(float dt)
{
    m_accumulatorSec += dt;

    // 誤差で「ほぼ1ステップ分」が0回にならないよう、わずかに余裕を持たせる
    int steps = static_cast<int>((m_accumulatorSec + TIME_EPSILON_SEC) / STEP_SEC);

    if (steps > MAX_STEPS_PER_FRAME)
    {
        // 追いつけない分は捨てる（まとめて回すとさらに重くなり、処理落ちが続くため）
        m_accumulatorSec = 0.0f;
        return MAX_STEPS_PER_FRAME;
    }

    m_accumulatorSec = std::max(0.0f, m_accumulatorSec - static_cast<float>(steps) * STEP_SEC);
    return steps;
}

float FixedStepTimer::GetAlpha() const
{
    return std::clamp(m_accumulatorSec / STEP_SEC, 0.0f, 1.0f);
}

uint32_t FixedStepTimer::GetStepTimeMs(uint32_t frameNowMs, int stepIndex, int stepCount) const
{
    // 最後のステップは「今」から余りの時間だけ過去。それより前は1ステップずつさらに過去
    const float lagSec = m_accumulatorSec + STEP_SEC * static_cast<float>(stepCount - 1 - stepIndex);
    return frameNowMs - static_cast<uint32_t>(lagSec * 1000.0f);
}