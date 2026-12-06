#include "Game/Car/TurntableComponent.h"

void TurntableComponent::Update(float dt)
{
    m_angleDeg += m_spinSpeed * dt;
    while (m_angleDeg >= 360.0f) m_angleDeg -= 360.0f;
}

CarMotionState TurntableComponent::GetMotionState() const
{
    CarMotionState state;
    state.pose = m_placement;
    state.pose.rotY += m_angleDeg;
    return state;
}