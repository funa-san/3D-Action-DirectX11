#include "Game/Car/TurntableComponent.h"
#include "Engine/Core/TimeManager.h"

void TurntableComponent::Update()
{
    m_angleDeg += m_spinSpeed * TimeManager::Instance().GetDeltaTime();
    while (m_angleDeg >= 360.0f) m_angleDeg -= 360.0f;
}

CarMotionState TurntableComponent::GetMotionState() const
{
    CarMotionState state;
    state.pose = m_placement;
    state.pose.rotY += m_angleDeg;
    return state;
}