#include "Game/Replay/ReplayCarDrive.h"
#include "Game/Car/CarWheelAnimator.h"
#include "Engine/Utility/MathUtility.h"

#include <algorithm>
#include <cmath>

ReplayCarDrive::ReplayCarDrive(const std::vector<ReplayCarFrame>& frames, float allScale)
    : m_frames(frames)
    , m_allScale(allScale)
{
}

void ReplayCarDrive::SetDisplayTime(int32_t displayMs, float playbackRate)
{
    m_displayMs = displayMs;
    m_playbackRate = playbackRate;
}

CarMotionState ReplayCarDrive::GetMotionState() const
{
    const ReplayCarFrame frame = GetDisplayedFrame();

    CarMotionState state;
    state.pose.posX = frame.posX;
    state.pose.posY = frame.posY;
    state.pose.posZ = frame.posZ;
    state.pose.rotX = frame.rotX;
    state.pose.rotY = frame.rotY;
    state.pose.rotZ = frame.rotZ;
    state.pose.scale = m_allScale;

    // タイヤは再生の速さに合わせて回す（一時停止中は止める）
    state.velocityX = frame.velX * m_playbackRate;
    state.velocityZ = frame.velZ * m_playbackRate;
    state.steerDeg = CarWheelAnimator::ToSteerDeg(frame.turn);
    state.isHandbrake = frame.handbrake;
    return state;
}

ReplayCarFrame ReplayCarDrive::GetDisplayedFrame() const
{
    if (m_frames.empty()) return ReplayCarFrame{};

    // 描く時刻より後の、最初の記録を探す（記録は時刻の早い順に並んでいる）
    const auto next = std::upper_bound(m_frames.begin(), m_frames.end(), m_displayMs,
        [](int32_t timeMs, const ReplayCarFrame& frame) { return timeMs < frame.timeMs; });

    // 記録の前後の外は、端の記録のまま止めておく
    ReplayCarFrame frame;
    if (next == m_frames.begin())
    {
        frame = m_frames.front();
    }
    else if (next == m_frames.end())
    {
        frame = m_frames.back();
    }
    else
    {
        // 前後2つの記録を、描く時刻の割合で混ぜる（本編の自車の補間と同じ）
        const ReplayCarFrame& before = *(next - 1);
        const ReplayCarFrame& after = *next;
        const int32_t spanMs = after.timeMs - before.timeMs;
        const float ratio = (spanMs > 0)
            ? static_cast<float>(m_displayMs - before.timeMs) / static_cast<float>(spanMs)
            : 1.0f;
        frame = Blend(before, after, std::clamp(ratio, 0.0f, 1.0f));
    }
    return frame;
}

ReplayCarFrame ReplayCarDrive::Blend(const ReplayCarFrame& from, const ReplayCarFrame& to, float ratio)
{
    ReplayCarFrame result = from;
    result.posX = std::lerp(from.posX, to.posX, ratio);
    result.posY = std::lerp(from.posY, to.posY, ratio);
    result.posZ = std::lerp(from.posZ, to.posZ, ratio);
    result.rotX = std::lerp(from.rotX, to.rotX, ratio);
    result.rotZ = std::lerp(from.rotZ, to.rotZ, ratio);

    // 向きは 359度 → 1度 のような所で逆回りしないよう、近い方へ回す
    result.rotY = MathUtility::WrapDegrees(from.rotY + MathUtility::ShortestAngleDeltaDeg(from.rotY, to.rotY) * ratio);

    result.velX = std::lerp(from.velX, to.velX, ratio);
    result.velZ = std::lerp(from.velZ, to.velZ, ratio);
    result.turn = std::lerp(from.turn, to.turn, ratio);
    return result;
}