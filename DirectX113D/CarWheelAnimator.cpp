#include "CarWheelAnimator.h"
#include "GameObject.h"
#include "MathUtility.h"

#include <cmath>
#include <algorithm>

void CarWheelAnimator::Update(float dt, float velocityX, float velocityZ,
    float bodyYawDeg, float targetSteerDeg, bool isHandbrake)
{
    // ステアリングをフレームレート非依存で補間する。
    // 0度/360度をまたいでも最短方向へ回すため差分を畳む
    const float steerBlend = MathUtility::FrameRateIndependentLerp(STEER_LERP_SPEED, dt);
    m_steerAngle += MathUtility::ShortestAngleDeltaDeg(m_steerAngle, targetSteerDeg) * steerBlend;

    // 速度は1/60秒あたりの移動量なので、経過フレーム数へ換算する
    const float frames = dt * 60.0f;

    // 車体の前後軸へ射影した符号付き速度。前進・後退の判別に使う
    const float radY = DirectX::XMConvertToRadians(bodyYawDeg);
    const float forwardSpeed = (velocityX * std::sin(radY)) + (velocityZ * std::cos(radY));

    // 実際の移動速度の大きさ
    const float travelSpeed = std::hypot(velocityX, velocityZ);

    // 前後どちらへ走っているかは、明確に走っているときだけ更新する
    if (!isHandbrake)
    {
        if (forwardSpeed < -ROLL_DIR_THRESHOLD)     m_rollDirection = -1.0f; // 前進
        else if (forwardSpeed > ROLL_DIR_THRESHOLD) m_rollDirection = 1.0f;  // 後退
    }

    float spinDelta = m_rollDirection * travelSpeed * SPIN_COEF * frames;

    // ストロボ効果を避けるため、回転の角速度に上限をかける
    const float maxDelta = MAX_SPIN_DEG_PER_SEC * dt;
    spinDelta = std::clamp(spinDelta, -maxDelta, maxDelta);

    m_frontSpin = MathUtility::WrapDegrees(m_frontSpin + spinDelta);

    // サイドブレーキ中は後輪をロックさせる
    if (!isHandbrake)
    {
        m_rearSpin = MathUtility::WrapDegrees(m_rearSpin + spinDelta);
    }
}

float CarWheelAnimator::GetSpinAngle(Wheel wheel) const
{
    // 左右のホイールはモデルがY軸180度で反転配置されているため、
    // 見た目を同じ向きに回すには符号を反転させる必要がある
    switch (wheel)
    {
    case Wheel::FrontLeft:  return -m_frontSpin;
    case Wheel::FrontRight: return  m_frontSpin;
    case Wheel::RearLeft:   return -m_rearSpin;
    case Wheel::RearRight:  return  m_rearSpin;
    }
    return 0.0f;
}

float CarWheelAnimator::GetSteerAngle(Wheel wheel) const
{
    // 操舵するのは前輪だけ
    return (wheel == Wheel::FrontLeft || wheel == Wheel::FrontRight) ? m_steerAngle : 0.0f;
}

DirectX::XMMATRIX CarWheelAnimator::ComposePartMatrix(
    const TransformData& local, const TransformData& world,
    float animRotXDeg, float animRotYDeg)
{
    using namespace DirectX;

    // パーツ自身のローカル行列
    const XMMATRIX mLocal =
        XMMatrixScaling(local.scale, local.scale, local.scale) *
        XMMatrixRotationRollPitchYaw(
            XMConvertToRadians(local.rotX + animRotXDeg),
            XMConvertToRadians(local.rotY + animRotYDeg),
            XMConvertToRadians(local.rotZ)) *
        XMMatrixTranslation(local.posX, local.posY, local.posZ);

    // 車体全体のワールド行列
    const XMMATRIX mWorld =
        XMMatrixScaling(world.scale, world.scale, world.scale) *
        XMMatrixRotationRollPitchYaw(
            XMConvertToRadians(world.rotX),
            XMConvertToRadians(world.rotY),
            XMConvertToRadians(world.rotZ)) *
        XMMatrixTranslation(world.posX, world.posY, world.posZ);

    return mLocal * mWorld;
}

void CarWheelAnimator::ApplyPartTransform(GameObject* obj,
    const TransformData& local, const TransformData& world,
    float animRotXDeg, float animRotYDeg)
{
    if (!obj) return;

    using namespace DirectX;

    const XMMATRIX finalWorld = ComposePartMatrix(local, world, animRotXDeg, animRotYDeg);

    XMVECTOR s, r, t;
    if (!XMMatrixDecompose(&s, &r, &t, finalWorld)) return;

    XMFLOAT3 fPos, fScale;
    XMFLOAT4 fRot;
    XMStoreFloat3(&fPos, t);
    XMStoreFloat3(&fScale, s);
    XMStoreFloat4(&fRot, r);

    obj->SetPos(fPos.x, fPos.y, fPos.z);
    obj->SetScale(fScale.x, fScale.y, fScale.z);

    // 分解して得た回転をそのまま渡す
    obj->SetRotQuaternion(fRot);
}