#include "Game/Car/TurntableComponent.h"

#include <cmath>

void TurntableComponent::Update(float dt)
{
    // 目標の速さへ、フレームの速さに関係なく同じ割合で近づける
    if (m_spinResponse > 0.0f)
    {
        const float blend = 1.0f - std::exp(-m_spinResponse * dt);
        m_spinSpeed += (m_targetSpinSpeed - m_spinSpeed) * blend;
    }

    m_angleDeg += m_spinSpeed * dt;
    while (m_angleDeg >= 360.0f) m_angleDeg -= 360.0f;
    while (m_angleDeg < 0.0f) m_angleDeg += 360.0f;
}

CarMotionState TurntableComponent::GetMotionState() const
{
    CarMotionState state = m_offset;
    state.pose = m_placement;
    state.pose.posX += m_offset.pose.posX;
    state.pose.posY += m_offset.pose.posY;
    state.pose.posZ += m_offset.pose.posZ;
    state.pose.rotX += m_offset.pose.rotX;
    state.pose.rotY += m_angleDeg + m_offset.pose.rotY;
    state.pose.rotZ += m_offset.pose.rotZ;
    return state;
}

void TurntableComponent::SetTargetSpinSpeed(float degPerSec, float response)
{
    m_targetSpinSpeed = degPerSec;
    m_spinResponse = response;
}
