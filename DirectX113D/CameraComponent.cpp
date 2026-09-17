#include "CameraComponent.h"
#include "GameObject.h"
#include "TimeManager.h"
#include "MathUtility.h"

#include <algorithm>
#include <cmath>

namespace {
    // 回り込みの補間係数
    constexpr float YAW_LERP_NORMAL = 0.05f;
    constexpr float YAW_LERP_CINEMATIC = 0.02f; // 開始演出ではゆっくり回り込む

    // 速さに応じてカメラを後ろへ引く最大量
    constexpr float MAX_SPEED_PULLBACK = 300.0f;

    // 引き始める速さ
    constexpr float PULLBACK_START_RATIO = 0.3f;

    // 速さで引き量が最大になる
    constexpr float PULLBACK_FULL_SPEED = 57.5f;

    // 距離の補間係数
    constexpr float DISTANCE_LERP = 0.05f;

    // 注視点を車体の上へずらす量
    constexpr float TARGET_HEIGHT_RATIO = 0.3f;
}

void CameraComponent::InitCamera(float width, float height)
{
    m_eye = { 0.0f, 100.0f, -500.0f };
    m_target = { 0.0f, 0.0f, 0.0f };

    // アスペクト比に基づく透視投影(Perspective)行列の作成
    m_proj = DirectX::XMMatrixPerspectiveFovLH(DirectX::XMConvertToRadians(45.0f), width / height, 1.0f, 20000.0f);
}

void CameraComponent::SetFollowTarget(GameObject* target, const float* baseRotY, const float* localRotY)
{
    m_followTarget = target;
    m_pBaseRotY = baseRotY;
    m_pLocalRotY = localRotY;

    // 追従対象が変わったので、前の対象との位置の差を速さとして扱わないようにする
    m_hasPrevFollowPos = false;
}

void CameraComponent::Update()
{
    if (!m_followTarget || !m_pBaseRotY || !m_pLocalRotY) return;

    const float dt = TimeManager::Instance().GetDeltaTime();
    const DirectX::XMFLOAT3 pos = m_followTarget->GetPos();

    // --- 回り込み（ヨー）の補間 ---
    const float carYawRad = DirectX::XMConvertToRadians((*m_pBaseRotY) + (*m_pLocalRotY));

    float diff = carYawRad - m_currentYaw;
    while (diff > DirectX::XM_PI)  diff -= DirectX::XM_2PI;
    while (diff < -DirectX::XM_PI) diff += DirectX::XM_2PI;

    const float yawLerp = m_isCinematicMode ? YAW_LERP_CINEMATIC : YAW_LERP_NORMAL;
    m_currentYaw += diff * MathUtility::FrameRateIndependentLerp(yawLerp, dt);

    // 速さに応じた距離
    float speed = 0.0f;
    const float frames = dt * 60.0f;

    if (!m_hasPrevFollowPos)
    {
        // 初回は補間せず、基準距離から始める
        m_currentDistance = m_distance;
    }
    else if (frames > 0.0f)
    {
        const float dx = pos.x - m_prevFollowPos.x;
        const float dz = pos.z - m_prevFollowPos.z;

        // カメラから遠ざかる向きの速さだけを使う
        speed = -(dx * std::sin(m_currentYaw) + dz * std::cos(m_currentYaw)) / frames;
    }

    m_prevFollowPos = pos;
    m_hasPrevFollowPos = true;

    // 最高速に対する割合
    const float speedRatio = std::clamp(speed / PULLBACK_FULL_SPEED, 0.0f, 1.0f);

    // 引き始めの速さから最高速までを 0〜1 に正規化する
    const float t = std::clamp(
        (speedRatio - PULLBACK_START_RATIO) / (1.0f - PULLBACK_START_RATIO), 0.0f, 1.0f);

    // smoothstep で立ち上がりと頭打ちを滑らかにする
    const float pullbackRatio = t * t * (3.0f - 2.0f * t);

    const float desiredDistance = m_distance + MAX_SPEED_PULLBACK * pullbackRatio;

    m_currentDistance += (desiredDistance - m_currentDistance)
        * MathUtility::FrameRateIndependentLerp(DISTANCE_LERP, dt);

    ApplyView(pos);
}

void CameraComponent::ApplyView(const DirectX::XMFLOAT3& followPos)
{
    using namespace DirectX;

    const XMVECTOR targetPos = XMLoadFloat3(&followPos);

    // 現在のヨーから、車の後方へ向かうベクトルを求める
    const XMVECTOR backDir = XMVector3Normalize(
        XMVector3TransformNormal(XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f), XMMatrixRotationY(m_currentYaw)));

    // 位置は補間せず、ターゲットに対して常にこの相対位置に置く
    const XMVECTOR eye = XMVectorAdd(
        XMVectorAdd(targetPos, XMVectorScale(backDir, m_currentDistance)),
        XMVectorSet(0.0f, m_height, 0.0f, 0.0f));

    const XMVECTOR target = XMVectorAdd(
        targetPos, XMVectorSet(0.0f, m_height * TARGET_HEIGHT_RATIO, 0.0f, 0.0f));

    XMStoreFloat3(&m_eye, eye);
    XMStoreFloat3(&m_target, target);
    m_view = XMMatrixLookAtLH(eye, target, XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f));
}

void CameraComponent::UpdateForEditor(const DirectX::XMFLOAT3& eye, const DirectX::XMFLOAT3& target)
{
    // エディタ操作時は補間を無視し、即座に座標と行列を上書きする
    m_eye = eye;
    m_target = target;
    DirectX::XMVECTOR vEye = DirectX::XMLoadFloat3(&m_eye);
    DirectX::XMVECTOR vTarget = DirectX::XMLoadFloat3(&m_target);
    DirectX::XMVECTOR vUp = DirectX::XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f);
    m_view = DirectX::XMMatrixLookAtLH(vEye, vTarget, vUp);
}

void CameraComponent::SnapToTarget()
{
    if (!m_followTarget || !m_pBaseRotY || !m_pLocalRotY) return;

    const DirectX::XMFLOAT3 pos = m_followTarget->GetPos();

    // 距離と速さの基準もリセットし、ワープ直後に引き量が跳ねないようにする
    m_currentDistance = m_distance;
    m_prevFollowPos = pos;
    m_hasPrevFollowPos = true;

    ApplyView(pos);
}