#include "CarVisualComponent.h"
#include "TimeManager.h"

namespace
{
    /**
     * @brief 描画パーツの種類を、アニメーター側の車輪種別へ変換する
     */
    CarWheelAnimator::Wheel ToAnimatorWheel(CarPartType type)
    {
        switch (type)
        {
        case CarPartType::WheelFL: return CarWheelAnimator::Wheel::FrontLeft;
        case CarPartType::WheelFR: return CarWheelAnimator::Wheel::FrontRight;
        case CarPartType::WheelRL: return CarWheelAnimator::Wheel::RearLeft;
        default:                   return CarWheelAnimator::Wheel::RearRight;
        }
    }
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

    // 物理で確定した入力を使う（ここで入力を読み直すと、操作不可の間もタイヤが動いてしまう）
    m_animator.Update(
        TimeManager::Instance().GetDeltaTime(),
        m_carController->GetVelocityX(),
        m_carController->GetVelocityZ(),
        m_pAllOffset->rotY,
        CarWheelAnimator::ToSteerDeg(m_carController->GetCurrentInput().turn),
        m_carController->IsHandbrake());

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

    // 車体はアニメーションを持たないので0のまま
    if (target.type != CarPartType::Body)
    {
        const CarWheelAnimator::Wheel wheel = ToAnimatorWheel(target.type);
        animRotX = m_animator.GetSpinAngle(wheel);
        animRotY = m_animator.GetSteerAngle(wheel);
    }

    CarWheelAnimator::ApplyPartTransform(
        target.obj, *target.localTransform, *m_pAllOffset, animRotX, animRotY);
}