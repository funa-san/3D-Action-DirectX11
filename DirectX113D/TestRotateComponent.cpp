#include "TestRotateComponent.h"
#include "GameObject.h"

void TestRotateComponent::Update()
{
    // 親オブジェクトが存在する場合のみ回転処理を適用する
    if (m_owner)
    {
        m_owner->AddRot(0.0f, m_rotSpeedY, 0.0f);
    }
}