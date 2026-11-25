#include "Engine/Core/FixedStepTimer.h"

#include <algorithm>
#include <cmath>

int FixedStepTimer::Advance(float dt)
{
    m_accumulatorSec += dt;

    // 誤差でほぼ1ステップ分が0回にならないよう、わずかに余裕を持たせる
    int steps = static_cast<int>((m_accumulatorSec + TIME_EPSILON_SEC) / STEP_SEC);

    if (steps > MAX_STEPS_PER_FRAME)
    {
        // 追いつけない分は捨てる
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
    // 最後のステップは今から余りの時間だけ過去。それより前は1ステップずつさらに過去
    const float lagSec = m_accumulatorSec + STEP_SEC * static_cast<float>(stepCount - 1 - stepIndex);
    return frameNowMs - static_cast<uint32_t>(lagSec * 1000.0f);
}

void FixedStepTimer::AlignTo(uint32_t frameNowMs, uint32_t anchorMs)
{
    // 最新のステップの時刻は今 − 余り、そろえたい時刻からちょうど何ステップ目かになる余りを求める
    // 余り =　今 − そろえたい時刻を1ステップで割った余り
    const double sinceAnchorSec = static_cast<double>(static_cast<int32_t>(frameNowMs - anchorMs)) / 1000.0;
    double remainderSec = std::fmod(sinceAnchorSec, static_cast<double>(STEP_SEC));
    if (remainderSec < 0.0) remainderSec += STEP_SEC;

    m_accumulatorSec = static_cast<float>(remainderSec);
}