#include "Course/BotCourse.h"

BotPose BotCourse::PoseAt(float progress) const
{
    const float angle = 2.0f * std::numbers::pi_v<float> * progress;
    BotPose pose;
    pose.x = m_radius * std::cos(angle);
    pose.z = m_radius * std::sin(angle);
    pose.headingRad = angle + std::numbers::pi_v<float> * 0.5f; // 円の接線の向き
    return pose;
}
