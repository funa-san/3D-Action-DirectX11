#include "CameraComponent.h"
#include "GameObject.h"

void CameraComponent::InitCamera(float width, float height)
{
    m_eye = { 0.0f, 100.0f, -500.0f };
    m_target = { 0.0f, 0.0f, 0.0f };
    // 透視投影行列の作成
    m_proj = DirectX::XMMatrixPerspectiveFovLH(DirectX::XMConvertToRadians(45.0f), width / height, 1.0f, 20000.0f);
}

void CameraComponent::SetFollowTarget(GameObject* target, const float* baseRotY, const float* localRotY)
{
    m_followTarget = target;
    m_pBaseRotY = baseRotY;
    m_pLocalRotY = localRotY;
}

void CameraComponent::Update()
{
    // ターゲットがセットされていなければ何もしない
    if (!m_followTarget || !m_pBaseRotY || !m_pLocalRotY) return;

    // 追従ターゲットの位置を取得
    DirectX::XMFLOAT3 pos = m_followTarget->GetPos();
    DirectX::XMVECTOR targetPos = DirectX::XMLoadFloat3(&pos);

    // 車体の合計回転角度(ラジアン)を計算
    float totalRotY = (*m_pBaseRotY) + (*m_pLocalRotY);
    float carYawRad = DirectX::XMConvertToRadians(totalRotY);

    // 車の角度とカメラの現在の角度の差を求める
    float diff = carYawRad - m_currentYaw;

    // 角度の最短距離を求めるための補正（360度回った時の逆回転バグ防止）
    while (diff > DirectX::XM_PI) diff -= DirectX::XM_2PI;
    while (diff < -DirectX::XM_PI) diff += DirectX::XM_2PI;

    // 差分の数％だけカメラの角度を更新（数値が小さいほどドリフト時に横腹がよく見える）
    m_currentYaw += diff * 0.05f;

    // カメラ自身の遅れた角度で回転行列を作成
    DirectX::XMMATRIX yawRot = DirectX::XMMatrixRotationY(m_currentYaw);

    // 後ろ方向ベクトルを計算
    DirectX::XMVECTOR backDir = DirectX::XMVector3TransformNormal(DirectX::XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f), yawRot);
    backDir = DirectX::XMVector3Normalize(backDir);

    // 目標のカメラ位置 (desiredEye) を計算
    DirectX::XMVECTOR desiredEye = DirectX::XMVectorAdd(
        DirectX::XMVectorAdd(targetPos, DirectX::XMVectorScale(backDir, m_distance)),
        DirectX::XMVectorSet(0.0f, m_height, 0.0f, 0.0f)
    );

    // 視点位置のスムージング（Lerp）
    DirectX::XMVECTOR currentEye = DirectX::XMLoadFloat3(&m_eye);
    DirectX::XMFLOAT3 cur, dst;
    DirectX::XMStoreFloat3(&cur, currentEye);
    DirectX::XMStoreFloat3(&dst, desiredEye);

    cur.x += (dst.x - cur.x) * m_smooth;
    cur.y += (dst.y - cur.y) * m_smooth;
    cur.z += (dst.z - cur.z) * m_smooth;

    DirectX::XMVECTOR nextEye = DirectX::XMLoadFloat3(&cur);
    DirectX::XMStoreFloat3(&m_eye, nextEye);

    // 目標の注視点 (desiredTarget) を計算
    DirectX::XMVECTOR desiredTarget = DirectX::XMVectorAdd(targetPos, DirectX::XMVectorSet(0.0f, m_height * 0.3f, 0.0f, 0.0f));

    DirectX::XMVECTOR currentTarget = DirectX::XMLoadFloat3(&m_target);
    DirectX::XMFLOAT3 curTar, dstTar;
    DirectX::XMStoreFloat3(&curTar, currentTarget);
    DirectX::XMStoreFloat3(&dstTar, desiredTarget);

    // 注視点位置のスムージング（視点より少し速く追従させる）
    float targetSmooth = m_smooth * 2.0f;
    curTar.x += (dstTar.x - curTar.x) * targetSmooth;
    curTar.y += (dstTar.y - curTar.y) * targetSmooth;
    curTar.z += (dstTar.z - curTar.z) * targetSmooth;

    DirectX::XMVECTOR nextTarget = DirectX::XMLoadFloat3(&curTar);
    DirectX::XMStoreFloat3(&m_target, nextTarget);

    // 最終的なビュー行列の更新
    m_view = DirectX::XMMatrixLookAtLH(nextEye, nextTarget, DirectX::XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f));
}

void CameraComponent::UpdateForEditor(const DirectX::XMFLOAT3& eye, const DirectX::XMFLOAT3& target)
{
    m_eye = eye;
    m_target = target;
    DirectX::XMVECTOR vEye = DirectX::XMLoadFloat3(&m_eye);
    DirectX::XMVECTOR vTarget = DirectX::XMLoadFloat3(&m_target);
    DirectX::XMVECTOR vUp = DirectX::XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f);
    m_view = DirectX::XMMatrixLookAtLH(vEye, vTarget, vUp);
}