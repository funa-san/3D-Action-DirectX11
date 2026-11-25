#include "Game/RemoteCar/SnapshotInterpolator.h"
#include "Engine/Utility/MathUtility.h"

#include <algorithm>
#include <cmath>

namespace
{
    /// @brief 2つの時刻の差（32bit の時刻は一周するので、引き算してから符号付きにする）
    int32_t DiffMs(uint32_t a, uint32_t b)
    {
        return static_cast<int32_t>(a - b);
    }
}

void SnapshotInterpolator::AddSnapshot(const RemoteCarState& state)
{
    Snapshot snapshot;
    snapshot.stateServerMs = state.stateServerMs;
    snapshot.posX = state.motion.posX;
    snapshot.posY = state.motion.posY;
    snapshot.posZ = state.motion.posZ;
    snapshot.yawDeg = state.motion.yawDeg;
    snapshot.rotX = state.rotX;
    snapshot.rotZ = state.rotZ;
    m_snapshots.push_back(snapshot);
    if (m_snapshots.size() > MAX_SNAPSHOTS) m_snapshots.pop_front();

    // 届くまでの遅れは、パケットごとに揺れるのでならす（そのまま使うと、描く時刻が前後に揺れて車が震える）
    const float ageMs = static_cast<float>(state.ageMs);
    m_smoothedAgeMs = m_hasAge ? m_smoothedAgeMs + (ageMs - m_smoothedAgeMs) * AGE_SMOOTHING : ageMs;
    m_hasAge = true;
}

void SnapshotInterpolator::Update(uint32_t nowServerMs, int bufferMs)
{
    if (m_snapshots.empty())
    {
        m_pose.reset();
        return;
    }

    // 描く時刻：今から、届くまでの遅れと余裕だけ戻した時刻（この時刻の前後が、もう届いているはず）
    const uint32_t renderMs = nowServerMs - static_cast<uint32_t>(m_smoothedAgeMs + static_cast<float>(bufferMs));

    // 描く時刻より後に計算された、最初の位置を探す
    size_t next = 0;
    while (next < m_snapshots.size() && DiffMs(m_snapshots[next].stateServerMs, renderMs) <= 0)
    {
        ++next;
    }

    Snapshot result;
    const bool isStarved = (next == m_snapshots.size());
    if (next == 0)
    {
        // 一番古いものより前の時刻（届き始めたばかり）：一番古い位置で待つ
        result = m_snapshots.front();
    }
    else if (isStarved)
    {
        // 次がまだ届いていない：最後に届いた位置で止めて待つ（予想はしない）
        result = m_snapshots.back();
    }
    else
    {
        // 前後2つの間を、計算した時刻の割合で補間する
        const Snapshot& before = m_snapshots[next - 1];
        const Snapshot& after = m_snapshots[next];
        const int32_t spanMs = DiffMs(after.stateServerMs, before.stateServerMs);
        const float ratio = (spanMs > 0)
            ? std::clamp(static_cast<float>(DiffMs(renderMs, before.stateServerMs)) / static_cast<float>(spanMs), 0.0f, 1.0f)
            : 1.0f;

        result.posX = std::lerp(before.posX, after.posX, ratio);
        result.posY = std::lerp(before.posY, after.posY, ratio);
        result.posZ = std::lerp(before.posZ, after.posZ, ratio);
        result.yawDeg = MathUtility::WrapDegrees(
            before.yawDeg + MathUtility::ShortestAngleDeltaDeg(before.yawDeg, after.yawDeg) * ratio);
        result.rotX = std::lerp(before.rotX, after.rotX, ratio);
        result.rotZ = std::lerp(before.rotZ, after.rotZ, ratio);
    }

    // 止めて待ち始めた回数を数える（余裕が足りないと増える。回線の揺れが大きいほど余裕が要る）
    if (isStarved && !m_isStarved) ++m_starvedCount;
    m_isStarved = isStarved;

    TransformData pose;
    pose.posX = result.posX;
    pose.posY = result.posY;
    pose.posZ = result.posZ;
    pose.rotX = result.rotX;
    pose.rotY = result.yawDeg;
    pose.rotZ = result.rotZ;
    m_pose = pose;
}

void SnapshotInterpolator::Clear()
{
    m_snapshots.clear();
    m_hasAge = false;
    m_smoothedAgeMs = 0.0f;
    m_pose.reset();
    m_isStarved = false;
    m_starvedCount = 0;
}