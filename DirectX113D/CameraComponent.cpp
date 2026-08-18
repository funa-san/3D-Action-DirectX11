#include "CameraComponent.h"
#include "GameObject.h"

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
}

void CameraComponent::Update()
{
    if (!m_followTarget || !m_pBaseRotY || !m_pLocalRotY) return;

    DirectX::XMVECTOR desiredEye = DirectX::XMVectorZero();
    DirectX::XMVECTOR desiredTarget = DirectX::XMVectorZero();

    // 車の現在の座標と角度を取得
    DirectX::XMFLOAT3 pos = m_followTarget->GetPos();
    DirectX::XMVECTOR targetPos = DirectX::XMLoadFloat3(&pos);

    float totalRotY = (*m_pBaseRotY) + (*m_pLocalRotY);
    float carYawRad = DirectX::XMConvertToRadians(totalRotY);

    // 車とカメラの角度差分を計算
    float diff = carYawRad - m_currentYaw;
    while (diff > DirectX::XM_PI) diff -= DirectX::XM_2PI;
    while (diff < -DirectX::XM_PI) diff += DirectX::XM_2PI;

    // カメラの回り込み（円軌道)
    float turnSpeed = m_isCinematicMode ? 0.02f : 0.05f; // 演出中はゆっくり回る
    m_currentYaw += diff * turnSpeed;

    // 角度から目標座標を算出
    DirectX::XMMATRIX yawRot = DirectX::XMMatrixRotationY(m_currentYaw);
    DirectX::XMVECTOR backDir = DirectX::XMVector3TransformNormal(DirectX::XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f), yawRot);
    backDir = DirectX::XMVector3Normalize(backDir);

    desiredEye = DirectX::XMVectorAdd(
        DirectX::XMVectorAdd(targetPos, DirectX::XMVectorScale(backDir, m_distance)),
        DirectX::XMVectorSet(0.0f, m_height, 0.0f, 0.0f)
    );
    desiredTarget = DirectX::XMVectorAdd(targetPos, DirectX::XMVectorSet(0.0f, m_height * 0.3f, 0.0f, 0.0f));

    // Lerp（線形補間）を用いたカメラ位置のスムージング
    DirectX::XMVECTOR currentEye = DirectX::XMLoadFloat3(&m_eye);
    DirectX::XMFLOAT3 cur, dst;
    DirectX::XMStoreFloat3(&cur, currentEye);
    DirectX::XMStoreFloat3(&dst, desiredEye);

    // 演出モードのときは少しゆっくりめ(0.05f)に回る
    float currentSmooth = m_isCinematicMode ? 0.05f : m_smooth;

    cur.x += (dst.x - cur.x) * currentSmooth;
    cur.y += (dst.y - cur.y) * currentSmooth;
    cur.z += (dst.z - cur.z) * currentSmooth;

    DirectX::XMVECTOR nextEye = DirectX::XMLoadFloat3(&cur);
    DirectX::XMStoreFloat3(&m_eye, nextEye);

    // 目標の注視点の計算とスムージング
    DirectX::XMVECTOR currentTarget = DirectX::XMLoadFloat3(&m_target);
    DirectX::XMFLOAT3 curTar, dstTar;
    DirectX::XMStoreFloat3(&curTar, currentTarget);
    DirectX::XMStoreFloat3(&dstTar, desiredTarget);

    // 注視点は視点よりも速く追従させることで、ターゲットを画面中心に捉えやすくする
    float targetSmooth = m_isCinematicMode ? 0.1f : (m_smooth * 2.0f);
    curTar.x += (dstTar.x - curTar.x) * targetSmooth;
    curTar.y += (dstTar.y - curTar.y) * targetSmooth;
    curTar.z += (dstTar.z - curTar.z) * targetSmooth;

    DirectX::XMVECTOR nextTarget = DirectX::XMLoadFloat3(&curTar);
    DirectX::XMStoreFloat3(&m_target, nextTarget);

    // 最終的なビュー行列の適用
    m_view = DirectX::XMMatrixLookAtLH(nextEye, nextTarget, DirectX::XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f));
}

void CameraComponent::UpdateForEditor(const DirectX::XMFLOAT3& eye, const DirectX::XMFLOAT3& target)
{
    // エディタ操作時はLerp補間を無視し、即座に座標と行列を上書きする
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

    DirectX::XMFLOAT3 pos = m_followTarget->GetPos();
    DirectX::XMVECTOR targetPos = DirectX::XMLoadFloat3(&pos);

    DirectX::XMMATRIX yawRot = DirectX::XMMatrixRotationY(m_currentYaw);
    DirectX::XMVECTOR backDir = DirectX::XMVector3TransformNormal(DirectX::XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f), yawRot);
    backDir = DirectX::XMVector3Normalize(backDir);

    DirectX::XMVECTOR desiredEye = DirectX::XMVectorAdd(
        DirectX::XMVectorAdd(targetPos, DirectX::XMVectorScale(backDir, m_distance)),
        DirectX::XMVectorSet(0.0f, m_height, 0.0f, 0.0f)
    );

    DirectX::XMVECTOR desiredTarget = DirectX::XMVectorAdd(targetPos, DirectX::XMVectorSet(0.0f, m_height * 0.3f, 0.0f, 0.0f));

    DirectX::XMStoreFloat3(&m_eye, desiredEye);
    DirectX::XMStoreFloat3(&m_target, desiredTarget);
    m_view = DirectX::XMMatrixLookAtLH(desiredEye, desiredTarget, DirectX::XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f));
}