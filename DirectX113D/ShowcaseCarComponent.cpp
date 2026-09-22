#include "ShowcaseCarComponent.h"
#include "TimeManager.h"
#include <cmath>

void ShowcaseCarComponent::Setup(const TransformData& allOffset)
{
    m_allOffset = allOffset;
}

void ShowcaseCarComponent::AddPart(GameObject* obj, const TransformData& localTransform)
{
    m_parts.push_back({ obj, localTransform });
}

void ShowcaseCarComponent::Update()
{
    const float dt = TimeManager::Instance().GetDeltaTime();

    // 毎フレーム自動で回転させる（度/秒で管理）
    m_carRotation += m_spinSpeed * dt;
    while (m_carRotation >= 360.0f) m_carRotation -= 360.0f;

    // 登録された全パーツに行列を適用
    for (const auto& part : m_parts)
    {
        ApplyTransform(part);
    }
}

void ShowcaseCarComponent::ApplyTransform(const ShowcasePart& part)
{
    if (!part.obj) return;

    const auto& local = part.localTransform;

    // ローカル行列
    DirectX::XMMATRIX mLocal =
        DirectX::XMMatrixScaling(local.scale, local.scale, local.scale) *
        DirectX::XMMatrixRotationRollPitchYaw(
            DirectX::XMConvertToRadians(local.rotX),
            DirectX::XMConvertToRadians(local.rotY),
            DirectX::XMConvertToRadians(local.rotZ)
        ) *
        DirectX::XMMatrixTranslation(local.posX, local.posY, local.posZ);

    // 全体のワールド行列（Y軸に m_carRotation を加算）
    DirectX::XMMATRIX mAll =
        DirectX::XMMatrixScaling(m_allOffset.scale, m_allOffset.scale, m_allOffset.scale) *
        DirectX::XMMatrixRotationRollPitchYaw(
            DirectX::XMConvertToRadians(m_allOffset.rotX),
            DirectX::XMConvertToRadians(m_allOffset.rotY + m_carRotation),
            DirectX::XMConvertToRadians(m_allOffset.rotZ)
        );

    // 合成して GameObject に適用
    DirectX::XMMATRIX finalWorld = mLocal * mAll;
    DirectX::XMVECTOR s, r, t;
    DirectX::XMMatrixDecompose(&s, &r, &t, finalWorld);

    DirectX::XMFLOAT3 fPos, fScale;
    DirectX::XMStoreFloat3(&fPos, t);
    DirectX::XMStoreFloat3(&fScale, s);

    part.obj->SetPos(fPos.x, fPos.y, fPos.z);
    part.obj->SetScale(fScale.x, fScale.y, fScale.z);

    part.obj->SetRot(
        DirectX::XMConvertToRadians(local.rotX + m_allOffset.rotX),
        DirectX::XMConvertToRadians(local.rotY + m_allOffset.rotY + m_carRotation),
        DirectX::XMConvertToRadians(local.rotZ + m_allOffset.rotZ)
    );
}