#include "CarVisualComponent.h"

void CarVisualComponent::SetupVisuals(TransformData* allOffset, std::map<std::string, TransformData>* transforms, std::shared_ptr<CarController> controller)
{
    m_pAllOffset = allOffset;
    m_pTransforms = transforms;
    m_carController = controller;
}

void CarVisualComponent::AddTarget(const std::string& name, GameObject* obj)
{
    m_targets[name] = obj;
}

void CarVisualComponent::Update()
{
    if (!m_pAllOffset || !m_pTransforms || !m_carController) return;

    for (auto& [name, obj] : m_targets)
    {
        ApplyTransform(name, obj);
    }
}

void CarVisualComponent::ApplyTransform(const std::string& name, GameObject* obj)
{
    auto& local = (*m_pTransforms)[name];

    // アニメーション用の変数を準備
    float animRotX = 0.0f;
    float animRotY = 0.0f;

    // タイヤごとにアニメーションを割り当てる
    if (name == "Wheel_FL") { animRotX = -m_carController->GetFrontSpin(); animRotY = m_carController->GetSteer(); }
    if (name == "Wheel_FR") { animRotX = m_carController->GetFrontSpin(); animRotY = m_carController->GetSteer(); }
    if (name == "Wheel_RL") { animRotX = -m_carController->GetRearSpin(); }
    if (name == "Wheel_RR") { animRotX = m_carController->GetRearSpin(); }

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

    obj->SetPos(fPos.x, fPos.y, fPos.z);
    obj->SetScale(fScale.x, fScale.y, fScale.z);

    // 回転は簡易的に加算で対応
    obj->SetRot(DirectX::XMConvertToRadians(local.rotX + m_pAllOffset->rotX + animRotX),
        DirectX::XMConvertToRadians(local.rotY + m_pAllOffset->rotY + animRotY),
        DirectX::XMConvertToRadians(local.rotZ + m_pAllOffset->rotZ));
}