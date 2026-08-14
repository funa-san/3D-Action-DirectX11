#include "CarVisualComponent.h"

void CarVisualComponent::SetupVisuals(TransformData* allOffset, std::shared_ptr<CarController> controller)
{
    m_pAllOffset = allOffset;
    m_carController = controller;
}

void CarVisualComponent::AddTarget(CarPartType type, GameObject* obj, TransformData* localTransform)
{
    m_targets.push_back({ type, obj, localTransform });
}

void CarVisualComponent::Update()
{
    if (!m_pAllOffset || !m_pTransforms || !m_carController) return;

    for (const auto& target : m_targets)
    {
        ApplyTransform(target);
    }
}

void CarVisualComponent::ApplyTransform(const VisualTarget& target)
{
    if (!target.obj || !target.localTransform) return;

    // アニメーション用の変数を準備
    float animRotX = 0.0f;
    float animRotY = 0.0f;

    // タイヤごとにアニメーションを割り当てる
    switch (target.type)
    {
    case CarPartType::WheelFL:
        animRotX = -m_carController->GetFrontSpin();
        animRotY = m_carController->GetSteer();
        break;
    case CarPartType::WheelFR:
        animRotX = m_carController->GetFrontSpin();
        animRotY = m_carController->GetSteer();
        break;
    case CarPartType::WheelRL:
        animRotX = -m_carController->GetRearSpin();
        break;
    case CarPartType::WheelRR:
        animRotX = m_carController->GetRearSpin();
        break;
    case CarPartType::Body:
    default:
        break;
    }

    // ポインタから直接座標を取得する
    auto& local = *(target.localTransform);

    // ホイール自身の行列
    DirectX::XMMATRIX mLocal =
        DirectX::XMMatrixScaling(local.scale, local.scale, local.scale) *
        DirectX::XMMatrixRotationRollPitchYaw(
            DirectX::XMConvertToRadians(local.rotX + animRotX),
            DirectX::XMConvertToRadians(local.rotY + animRotY),
            DirectX::XMConvertToRadians(local.rotZ)
        ) *
        DirectX::XMMatrixTranslation(local.posX, local.posY, local.posZ);

    // 車体全体の行列
    DirectX::XMMATRIX mAll =
        DirectX::XMMatrixScaling(m_pAllOffset->scale, m_pAllOffset->scale, m_pAllOffset->scale) *
        DirectX::XMMatrixRotationRollPitchYaw(DirectX::XMConvertToRadians(m_pAllOffset->rotX),
            DirectX::XMConvertToRadians(m_pAllOffset->rotY),
            DirectX::XMConvertToRadians(m_pAllOffset->rotZ)) *
        DirectX::XMMatrixTranslation(m_pAllOffset->posX, m_pAllOffset->posY, m_pAllOffset->posZ);

    // 合成
    DirectX::XMMATRIX finalWorld = mLocal * mAll;

    // 分解して GameObject にセット
    DirectX::XMVECTOR s, r, t;
    DirectX::XMMatrixDecompose(&s, &r, &t, finalWorld);

    DirectX::XMFLOAT3 fPos, fScale;
    DirectX::XMStoreFloat3(&fPos, t);
    DirectX::XMStoreFloat3(&fScale, s);

    target.obj->SetPos(fPos.x, fPos.y, fPos.z);
    target.obj->SetScale(fScale.x, fScale.y, fScale.z);

    // 回転は簡易的に加算で対応
    target.obj->SetRot(DirectX::XMConvertToRadians(local.rotX + m_pAllOffset->rotX + animRotX),
        DirectX::XMConvertToRadians(local.rotY + m_pAllOffset->rotY + animRotY),
        DirectX::XMConvertToRadians(local.rotZ + m_pAllOffset->rotZ));
}