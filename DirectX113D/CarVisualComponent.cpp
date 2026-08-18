#include "CarVisualComponent.h"

namespace {
    // アニメーション用の定数を定義（マジックナンバーの排除）
    constexpr float MAX_STEER_ANGLE = -30.0f;   ///< 最大ステアリング角度
    constexpr float STEER_LERP_SPEED = 0.2f;    ///< ステアリングの補間速度
    constexpr float WHEEL_SPIN_MULTIPLIER = 1.0f; ///< 速度に対するタイヤの回転係数
}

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
    if (!m_pAllOffset || !m_carController) return;

    // 親のコントローラーから現在の速度と入力状態を取得
    float forwardSpeed = m_carController->GetForwardSpeed();
    float targetSteerAngle = 0.0f;
    bool isHandbrake = false;

    if (auto input = m_carController->GetInputStrategy())
    {
        CarInputState state = input->GetInput(m_pAllOffset);
        targetSteerAngle = state.turn * MAX_STEER_ANGLE;
        isHandbrake = state.handbrake;
    }

    // ステアリングを滑らかに補間
    m_steerAngle += (targetSteerAngle - m_steerAngle) * STEER_LERP_SPEED;

    // 前輪の回転アニメーション計算
    m_frontSpinAngle += forwardSpeed * WHEEL_SPIN_MULTIPLIER;
    if (m_frontSpinAngle > 360.0f) m_frontSpinAngle -= 360.0f;
    if (m_frontSpinAngle < 0.0f) m_frontSpinAngle += 360.0f;

    // 後輪の回転（サイドブレーキ中はタイヤをロックさせる）
    if (!isHandbrake) {
        m_rearSpinAngle += forwardSpeed * WHEEL_SPIN_MULTIPLIER;
        if (m_rearSpinAngle > 360.0f) m_rearSpinAngle -= 360.0f;
        if (m_rearSpinAngle < 0.0f) m_rearSpinAngle += 360.0f;
    }

    // 登録された全パーツに対して行列計算を適用
    for (const auto& target : m_targets)
    {
        ApplyTransform(target);
    }
}

void CarVisualComponent::ApplyTransform(const VisualTarget& target)
{
    if (!target.obj || !target.localTransform) return;

    float animRotX = 0.0f;
    float animRotY = 0.0f;

    // パーツの種類に応じて適用するアニメーションを切り替える
    switch (target.type)
    {
    case CarPartType::WheelFL:
        animRotX = -m_frontSpinAngle;
        animRotY = m_steerAngle;
        break;
    case CarPartType::WheelFR:
        animRotX = m_frontSpinAngle;
        animRotY = m_steerAngle;
        break;
    case CarPartType::WheelRL:
        animRotX = -m_rearSpinAngle;
        break;
    case CarPartType::WheelRR:
        animRotX = m_rearSpinAngle;
        break;
    case CarPartType::Body:
    default:
        break;
    }

    auto& local = *(target.localTransform);

    // パーツ自身のローカル行列
    DirectX::XMMATRIX mLocal =
        DirectX::XMMatrixScaling(local.scale, local.scale, local.scale) *
        DirectX::XMMatrixRotationRollPitchYaw(
            DirectX::XMConvertToRadians(local.rotX + animRotX),
            DirectX::XMConvertToRadians(local.rotY + animRotY),
            DirectX::XMConvertToRadians(local.rotZ)
        ) *
        DirectX::XMMatrixTranslation(local.posX, local.posY, local.posZ);

    // 車体全体のワールド行列
    DirectX::XMMATRIX mAll =
        DirectX::XMMatrixScaling(m_pAllOffset->scale, m_pAllOffset->scale, m_pAllOffset->scale) *
        DirectX::XMMatrixRotationRollPitchYaw(
            DirectX::XMConvertToRadians(m_pAllOffset->rotX),
            DirectX::XMConvertToRadians(m_pAllOffset->rotY),
            DirectX::XMConvertToRadians(m_pAllOffset->rotZ)) *
        DirectX::XMMatrixTranslation(m_pAllOffset->posX, m_pAllOffset->posY, m_pAllOffset->posZ);

    // 行列の合成と分解によるGameObjectへの適用
    DirectX::XMMATRIX finalWorld = mLocal * mAll;
    DirectX::XMVECTOR s, r, t;
    DirectX::XMMatrixDecompose(&s, &r, &t, finalWorld);

    DirectX::XMFLOAT3 fPos, fScale;
    DirectX::XMStoreFloat3(&fPos, t);
    DirectX::XMStoreFloat3(&fScale, s);

    target.obj->SetPos(fPos.x, fPos.y, fPos.z);
    target.obj->SetScale(fScale.x, fScale.y, fScale.z);
    target.obj->SetRot(
        DirectX::XMConvertToRadians(local.rotX + m_pAllOffset->rotX + animRotX),
        DirectX::XMConvertToRadians(local.rotY + m_pAllOffset->rotY + animRotY),
        DirectX::XMConvertToRadians(local.rotZ + m_pAllOffset->rotZ)
    );
}