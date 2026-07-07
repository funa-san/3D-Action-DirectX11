#include "TestRotateComponent.h"
#include "GameObject.h"

void TestRotateComponent::Update()
{
    if (m_owner)
    {
        m_owner->AddRot(0.0f, 0.01f, 0.0f);
    }
}