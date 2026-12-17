#include "Engine/Graphics/Camera/Camera.h"
#include "Engine/Object/GameObject.h"
#include "Engine/Utility/MathUtility.h"

#include <algorithm>
#include <cmath>

namespace {
    // 画角の範囲（調整画面で大きく動かしても、投影が壊れないように）
    constexpr float MIN_FOV_DEG = 10.0f;
    constexpr float MAX_FOV_DEG = 120.0f;

    /// @brief 角度の差を -π〜π に畳む
    float WrapAngle(float rad)
    {
        while (rad > DirectX::XM_PI)  rad -= DirectX::XM_2PI;
        while (rad < -DirectX::XM_PI) rad += DirectX::XM_2PI;
        return rad;
    }

    // 車が向きを変える速さを、毎フレームの細かいぶれをならしてから使う割合
    constexpr float YAW_RATE_FILTER = 0.15f;

    /// @brief 今の値を目標へ、フレームレートによらない割合で近づける
    float Approach(float current, float target, float follow, float dt)
    {
        return current + (target - current) * MathUtility::FrameRateIndependentLerp(follow, dt);
    }

    /**
     * @brief 目標へ、ばね（臨界減衰）のように近づける
     * @details
     * Approach は目標が変わった瞬間に一番速く動くので、A / D を切り替えるとカメラが「ガクッ」と動き出す。
     * こちらは速度を持って加速・減速するので、動き出しも止まり際もなめらかになる（Game Programming Gems 4 の式）
     * @param velocity 今の速度（呼ぶたびに更新する）
     * @param smoothTime 目標に追いつくまでのおおよその時間（秒）
     */
    float SmoothDamp(float current, float target, float& velocity, float smoothTime, float dt)
    {
        smoothTime = std::max(smoothTime, 0.0001f);
        const float omega = 2.0f / smoothTime;
        const float x = omega * dt;
        const float decay = 1.0f / (1.0f + x + 0.48f * x * x + 0.235f * x * x * x);
        const float change = current - target;
        const float temp = (velocity + omega * change) * dt;
        velocity = (velocity - omega * temp) * decay;
        return target + (change + temp) * decay;
    }
}

Camera::Camera(float width, float height)
{
    m_eye = { 0.0f, 100.0f, -500.0f };
    m_target = { 0.0f, 0.0f, 0.0f };

    // アスペクト比に基づく透視投影(Perspective)行列の作成
    m_aspect = (height > 0.0f) ? width / height : 16.0f / 9.0f;
    m_currentFovDeg = m_tuning.fovDeg;
    ApplyProjection();
}

void Camera::SetFollowTarget(GameObject* target)
{
    m_followTarget = target;

    // 追従対象が変わったので、前の対象との位置の差を速さとして扱わないようにする
    m_hasPrevFollowPos = false;
}

void Camera::Update(float dt)
{
    if (!m_followTarget || m_isScripted) return;

    const DirectX::XMFLOAT3 pos = m_followTarget->GetPos();

    // 追う相手の向き（車は、見た目の部品が表示用の姿勢の向きを書き込んでいる）
    const float carYawRad = m_followTarget->GetRot().y;

    // 前フレームからの移動（速さに使う）
    const float frames = dt * 60.0f;
    const bool hasMove = m_hasPrevFollowPos && frames > 0.0f;
    const float dx = hasMove ? pos.x - m_prevFollowPos.x : 0.0f;
    const float dz = hasMove ? pos.z - m_prevFollowPos.z : 0.0f;

    // --- 回り込み（ヨー）：基本は車の真後ろに付く。ばねで動かし、向きが急に変わっても反動を出さない ---
    // スピン中は車の向きを追わない（くるくる回る向きを追うと、カメラが振り回される）。
    // ばねの速度も止めておき、終わったら今の向きから車の真後ろへなめらかに回り込む
    if (m_isSpinning)
    {
        m_yawVelocity = 0.0f;
    }
    else
    {
        const float diff = WrapAngle(carYawRad - m_currentYaw);
        m_currentYaw = SmoothDamp(m_currentYaw, m_currentYaw + diff, m_yawVelocity, m_tuning.yawSmoothTime, dt);
    }

    // 速さに応じた距離
    float speed = 0.0f;

    // 車が向きを変えている速さ（度/秒）
    m_carYawRateDeg = 0.0f;

    if (!m_hasPrevFollowPos)
    {
        // 初回は補間せず、基準距離から始める
        m_currentDistance = m_distance;
    }
    else if (hasMove)
    {
        // カメラから遠ざかる向きの速さだけを使う
        speed = -(dx * std::sin(m_currentYaw) + dz * std::cos(m_currentYaw)) / frames;

        // スピン中の回る速さは曲がっているのではないので、斜めから見る振りには使わない
        if (!m_isSpinning)
        {
            m_carYawRateDeg = DirectX::XMConvertToDegrees(WrapAngle(carYawRad - m_prevCarYaw)) / dt;
        }
    }

    m_prevFollowPos = pos;
    m_prevCarYaw = carYawRad;
    m_hasPrevFollowPos = true;

    // --- 加速：速さで後ろへ引く ---
    // 最高速に対する割合
    const float fullSpeed = std::max(m_tuning.pullbackFullSpeed, 0.001f);
    const float speedRatio = std::clamp(speed / fullSpeed, 0.0f, 1.0f);

    // 引き始めの速さから最高速までを 0〜1 に正規化する
    const float startRatio = std::clamp(m_tuning.pullbackStartRatio, 0.0f, 0.99f);
    const float t = std::clamp((speedRatio - startRatio) / (1.0f - startRatio), 0.0f, 1.0f);

    // smoothstep で立ち上がりと頭打ちを滑らかにする
    m_speedRatio = t * t * (3.0f - 2.0f * t);

    // --- ダッシュ：始まりは速く、終わりはゆっくり効かせる ---
    const float boostTarget = m_isBoosting ? 1.0f : 0.0f;
    const float boostFollow = (boostTarget > m_boostBlend) ? m_tuning.boostFollowIn : m_tuning.boostFollowOut;
    m_boostBlend = Approach(m_boostBlend, boostTarget, boostFollow, dt);

    const float desiredDistance = m_distance
        + m_tuning.pullbackMax * m_speedRatio
        + m_tuning.boostDistanceAdd * m_boostBlend;
    m_currentDistance = Approach(m_currentDistance, desiredDistance, m_tuning.distanceFollow, dt);

    // --- 曲がる：曲がる向きの外側へずらし、斜め後ろから車の側面を見る ---
    // 車が向きを変える速さ（ぶれをならしたもの）に比例させ、ばねで動かす。
    // A / D を切り替えると目標が左右に入れ替わるが、カメラはゆっくり加速して真ん中を通り、ゆっくり止まる
    m_smoothedYawRateDeg = Approach(m_smoothedYawRateDeg, m_carYawRateDeg, YAW_RATE_FILTER, dt);
    const float fullYawRate = std::max(m_tuning.cornerFullYawRateDeg, 1.0f);
    const float cornerRatio = std::clamp(m_smoothedYawRateDeg / fullYawRate, -1.0f, 1.0f);
    const float cornerTarget = -cornerRatio * DirectX::XMConvertToRadians(m_tuning.cornerYawDeg);
    m_cornerYaw = SmoothDamp(m_cornerYaw, cornerTarget, m_cornerVelocity, m_tuning.cornerSmoothTime, dt);

    // --- 画角：加速とダッシュで広げる ---
    const float desiredFov = std::clamp(
        m_tuning.fovDeg + m_tuning.speedFovAdd * m_speedRatio + m_tuning.boostFovAdd * m_boostBlend,
        MIN_FOV_DEG, MAX_FOV_DEG);
    m_currentFovDeg = Approach(m_currentFovDeg, desiredFov, m_tuning.fovFollow, dt);
    ApplyProjection();

    ApplyView(pos);
}

void Camera::ApplyView(const DirectX::XMFLOAT3& followPos)
{
    using namespace DirectX;

    const XMVECTOR targetPos = XMLoadFloat3(&followPos);

    // 現在のヨー（曲がっている時の振りを足す）から、車の後方へ向かうベクトルを求める
    const XMVECTOR backDir = XMVector3Normalize(
        XMVector3TransformNormal(XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f), XMMatrixRotationY(m_currentYaw + m_cornerYaw)));

    const float height = m_height + m_tuning.boostHeightAdd * m_boostBlend;

    // 位置は補間せず、ターゲットに対して常にこの相対位置に置く
    const XMVECTOR eye = XMVectorAdd(
        XMVectorAdd(targetPos, XMVectorScale(backDir, m_currentDistance)),
        XMVectorSet(0.0f, height, 0.0f, 0.0f));

    const XMVECTOR target = XMVectorAdd(
        targetPos, XMVectorSet(0.0f, height * m_tuning.lookHeightRatio, 0.0f, 0.0f));

    XMStoreFloat3(&m_eye, eye);
    XMStoreFloat3(&m_target, target);
    m_view = XMMatrixLookAtLH(eye, target, XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f));
}

void Camera::ApplyProjection()
{
    m_proj = DirectX::XMMatrixPerspectiveFovLH(DirectX::XMConvertToRadians(m_currentFovDeg), m_aspect, 1.0f, 20000.0f);
}

void Camera::UpdateForEditor(const DirectX::XMFLOAT3& eye, const DirectX::XMFLOAT3& target)
{
    // エディタ操作時は補間を無視し、即座に座標と行列を上書きする
    m_eye = eye;
    m_target = target;
    DirectX::XMVECTOR vEye = DirectX::XMLoadFloat3(&m_eye);
    DirectX::XMVECTOR vTarget = DirectX::XMLoadFloat3(&m_target);
    DirectX::XMVECTOR vUp = DirectX::XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f);
    m_view = DirectX::XMMatrixLookAtLH(vEye, vTarget, vUp);
}

void Camera::SetScriptedPose(const DirectX::XMFLOAT3& eye, const DirectX::XMFLOAT3& target)
{
    m_isScripted = true;
    UpdateForEditor(eye, target);
}

void Camera::EndScripted()
{
    m_isScripted = false;
    if (m_followTarget) m_currentYaw = m_followTarget->GetRot().y;
    SnapToTarget();
}

void Camera::SnapToTarget()
{
    if (!m_followTarget) return;

    const DirectX::XMFLOAT3 pos = m_followTarget->GetPos();

    // 距離と速さの基準もリセットし、ワープ直後に引き量が跳ねないようにする
    m_currentDistance = m_distance;
    m_prevFollowPos = pos;
    m_prevCarYaw = m_followTarget->GetRot().y;
    m_hasPrevFollowPos = true;

    // 曲がる・ダッシュの効きと画角も、通常の状態から始める
    m_cornerYaw = 0.0f;
    m_cornerVelocity = 0.0f;
    m_yawVelocity = 0.0f;
    m_smoothedYawRateDeg = 0.0f;
    m_boostBlend = 0.0f;
    m_speedRatio = 0.0f;
    m_currentFovDeg = m_tuning.fovDeg;
    ApplyProjection();

    ApplyView(pos);
}
