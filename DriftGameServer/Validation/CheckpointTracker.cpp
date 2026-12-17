#include "Validation/CheckpointTracker.h"

#include <algorithm>
#include <cmath>
#include "Connection/Packet.h"

void CheckpointTracker::Start(std::span<const CourseCheckpoint> checkpoints, uint64_t goTimeMs)
{
    *this = CheckpointTracker{};
    m_checkpoints = checkpoints;
    m_goTimeMs = goTimeMs;
    m_lapStartMs = goTimeMs;
}

void CheckpointTracker::OnPosition(float x, float z, uint64_t nowMs)
{
    if (m_checkpoints.empty() || nowMs < m_goTimeMs || IsCourseCompleted()) return;

    const size_t next = static_cast<size_t>(m_passedCount) % m_checkpoints.size();
    const bool isLastOfLap = (next + 1 == m_checkpoints.size());

    // 1周の最後だけ、かかった時間も見る（どんなに速い車でも、これより早くは回れない）
    const bool isTooEarly = isLastOfLap && nowMs - m_lapStartMs < MIN_LAP_MS;

    if (!isTooEarly && CouldHavePassed(m_checkpoints[next], x, z, nowMs))
    {
        ++m_passedCount;
        if (isLastOfLap) m_lapStartMs = nowMs;
    }

    m_hasPosition = true;
    m_lastX = x;
    m_lastZ = z;
    m_lastMs = nowMs;
}

bool CheckpointTracker::CouldHavePassed(const CourseCheckpoint& checkpoint, float x, float z, uint64_t nowMs) const
{
    const float toNow = std::hypot(x - checkpoint.posX, z - checkpoint.posZ) - COURSE_CHECKPOINT_RADIUS;
    if (toNow <= 0.0f) return true; // 今、上にいる
    if (!m_hasPosition) return false;

    // 前の位置 → チェックポイントの縁 → 今の位置 と走った道のりが、この間に走れる距離に収まるか
    const float fromLast = (std::max)(0.0f,
        std::hypot(m_lastX - checkpoint.posX, m_lastZ - checkpoint.posZ) - COURSE_CHECKPOINT_RADIUS);
    const uint64_t gapMs = (std::min)(nowMs - m_lastMs, MAX_GAP_MS);
    return fromLast + toNow <= MAX_SPEED_PER_SEC * static_cast<float>(gapMs) / 1000.0f;
}

float CheckpointTracker::LimitProgress(float progress) const
{
    if (IsCourseCompleted()) return progress;

    // まだ終えていない周のゴールの、1目盛り手前まで（中継する時に量子化し直しても、ゴールに届かない）
    const int completedLaps = m_passedCount / static_cast<int>(m_checkpoints.size());
    return (std::min)(progress, static_cast<float>(completedLaps + 1) - RACE_PROGRESS_STEP);
}

bool CheckpointTracker::IsCourseCompleted() const
{
    return m_passedCount >= static_cast<int>(m_checkpoints.size()) * RACE_LAP_COUNT;
}
