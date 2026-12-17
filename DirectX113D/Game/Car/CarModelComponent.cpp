#include "Game/Car/CarModelComponent.h"
#include "Engine/Graphics/Effect/GlowRenderer.h"
#include "Engine/Object/GameObject.h"
#include "Engine/Resource/ModelType.h"

CarModelComponent::CarModelComponent(ModelType* bodyModel, ModelType* wheelModel, const CarPartsTransforms& parts)
    : m_bodyModel(bodyModel)
    , m_wheelModel(wheelModel)
    , m_parts(parts)
{
}

const ICarMotionSource* CarModelComponent::FindMotionSource()
{
    if (!m_motion && m_owner)
    {
        m_motion = m_owner->GetComponent<ICarMotionSource>();
    }
    return m_motion;
}

void CarModelComponent::Update(float dt)
{
    const ICarMotionSource* motion = FindMotionSource();
    if (!motion) return;

    const CarMotionState state = motion->GetMotionState();
    m_animator.Update(dt,
        state.velocityX, state.velocityZ, state.pose.rotY, state.steerDeg, state.isHandbrake);
    m_brakeLamp.Update(dt, state.isHandbrake);

    // 描く姿勢を GameObject の位置と向きにも写す
    const TransformData& pose = state.pose;
    m_owner->SetPos(pose.posX, pose.posY, pose.posZ);
    m_owner->SetRot(
        DirectX::XMConvertToRadians(pose.rotX),
        DirectX::XMConvertToRadians(pose.rotY),
        DirectX::XMConvertToRadians(pose.rotZ));
}

void CarModelComponent::Draw(ID3D11DeviceContext* context, DirectX::XMMATRIX view, DirectX::XMMATRIX proj)
{
    const ICarMotionSource* motion = FindMotionSource();
    if (!motion) return;

    // 姿勢は描く直前に読む（動かす部品の Update がこの部品より後に呼ばれても、1フレーム遅れない）
    const TransformData pose = motion->GetMotionState().pose;
    DrawPose(context, view, proj, pose, m_alpha);

    // ランプの光（位置を見せるだけのゴーストは DrawPose で描くので、光らない）
    DirectX::XMFLOAT3 cameraPos;
    DirectX::XMStoreFloat3(&cameraPos, DirectX::XMMatrixInverse(nullptr, view).r[3]);
    m_glows.clear();
    m_brakeLamp.Emit(pose, m_parts.body.posY, cameraPos, m_alpha, m_glows);
    for (const GlowQuad& glow : m_glows)
    {
        GlowRenderer::Instance().Add(glow);
    }
}

void CarModelComponent::DrawPose(ID3D11DeviceContext* context, DirectX::XMMATRIX view, DirectX::XMMATRIX proj,
    const TransformData& pose, float alpha) const
{
    using Wheel = CarWheelAnimator::Wheel;
    const DirectX::XMFLOAT2 uvScale = { 1.0f, 1.0f };

    // パーツの姿勢と車体全体の姿勢を合成して描く
    const auto drawPart = [&](ModelType* type, const TransformData& local, float spinDeg, float steerDeg)
        {
            Model* model = type ? type->GetModelData() : nullptr;
            if (!model) return;

            const DirectX::XMMATRIX world = CarWheelAnimator::ComposePartMatrix(local, pose, spinDeg, steerDeg);
            model->Draw(context, world, view, proj, uvScale, alpha);
        };

    drawPart(m_bodyModel, m_parts.body, 0.0f, 0.0f);
    drawPart(m_wheelModel, m_parts.wheelFL, m_animator.GetSpinAngle(Wheel::FrontLeft), m_animator.GetSteerAngle(Wheel::FrontLeft));
    drawPart(m_wheelModel, m_parts.wheelFR, m_animator.GetSpinAngle(Wheel::FrontRight), m_animator.GetSteerAngle(Wheel::FrontRight));
    drawPart(m_wheelModel, m_parts.wheelRL, m_animator.GetSpinAngle(Wheel::RearLeft), m_animator.GetSteerAngle(Wheel::RearLeft));
    drawPart(m_wheelModel, m_parts.wheelRR, m_animator.GetSpinAngle(Wheel::RearRight), m_animator.GetSteerAngle(Wheel::RearRight));
}