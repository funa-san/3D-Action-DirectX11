#include "Camera.h"
#include "GameObject.h"

Camera::Camera(float width, float height) 
{
    m_eye = { 0, 100, -500 };
    m_target = { 0, 0, 0 };
    // 透視投影行列の作成
    m_proj = DirectX::XMMatrixPerspectiveFovLH(DirectX::XMConvertToRadians(45.0f), width / height, 0.1f, 50000.0f);
}

void Camera::Update(const GameObject& target, float carYawRad)
{
    // 車の位置
    DirectX::XMFLOAT3 pos = target.GetPos();
    DirectX::XMVECTOR targetPos = DirectX::XMLoadFloat3(&pos);

    // 車の角度(carYawRad)とカメラの角度(m_currentYaw)の差を求める
    float diff = carYawRad - m_currentYaw;

    // ※角度の最短距離を求めるための補正（これがないと360度回った時にカメラが逆回転してバグります）
    while (diff > DirectX::XM_PI) diff -= DirectX::XM_2PI;
    while (diff < -DirectX::XM_PI) diff += DirectX::XM_2PI;

    // 差分の数％だけカメラの角度を更新（数値が小さいほどドリフト時に横腹がよく見えます！）
    m_currentYaw += diff * 0.05f;

    // 車の角度ではなく「カメラ自身の遅れた角度」で回転行列を作る
    DirectX::XMMATRIX yawRot = DirectX::XMMatrixRotationY(m_currentYaw);

    // 後ろ方向ベクトルを計算
    DirectX::XMVECTOR backDir = DirectX::XMVector3TransformNormal(DirectX::XMVectorSet(0, 0, 1, 0), yawRot);
    backDir = DirectX::XMVector3Normalize(backDir);

    // 目標のカメラ位置 (desiredEye) を計算
    DirectX::XMVECTOR desiredEye = DirectX::XMVectorAdd(
        DirectX::XMVectorAdd(targetPos, DirectX::XMVectorScale(backDir, m_distance)),
        DirectX::XMVectorSet(0, m_height, 0, 0)
    );

    // スムージング
    DirectX::XMVECTOR currentEye = DirectX::XMLoadFloat3(&m_eye);
    DirectX::XMFLOAT3 cur, dst;
    DirectX::XMStoreFloat3(&cur, currentEye);
    DirectX::XMStoreFloat3(&dst, desiredEye);

    // 前後・高さはそのままスムージング
    cur.x += (dst.x - cur.x) * m_smooth;
    cur.y += (dst.y - cur.y) * m_smooth;
    cur.z += (dst.z - cur.z) * m_smooth;

    DirectX::XMVECTOR nextEye = DirectX::XMLoadFloat3(&cur);
    DirectX::XMStoreFloat3(&m_eye, nextEye);

    // 注視点
    DirectX::XMVECTOR desiredTarget = DirectX::XMVectorAdd(targetPos, DirectX::XMVectorSet(0, m_height * 0.3f, 0, 0));

    DirectX::XMVECTOR currentTarget = DirectX::XMLoadFloat3(&m_target);
    DirectX::XMFLOAT3 curTar, dstTar;
    DirectX::XMStoreFloat3(&curTar, currentTarget);
    DirectX::XMStoreFloat3(&dstTar, desiredTarget);

    // 注視点にもスムージングをかける（
    float targetSmooth = m_smooth * 2.0f;
    curTar.x += (dstTar.x - curTar.x) * targetSmooth;
    curTar.y += (dstTar.y - curTar.y) * targetSmooth;
    curTar.z += (dstTar.z - curTar.z) * targetSmooth;

    DirectX::XMVECTOR nextTarget = DirectX::XMLoadFloat3(&curTar);
    DirectX::XMStoreFloat3(&m_target, nextTarget);

    // ビュー行列の更新
    m_view = DirectX::XMMatrixLookAtLH(nextEye, nextTarget, DirectX::XMVectorSet(0, 1, 0, 0));
}

void Camera::UpdateForEditor(const DirectX::XMFLOAT3& eye, const DirectX::XMFLOAT3& target)
{
    m_eye = eye;
    m_target = target;
    DirectX::XMVECTOR vEye = DirectX::XMLoadFloat3(&m_eye);
    DirectX::XMVECTOR vTarget = DirectX::XMLoadFloat3(&m_target);
    DirectX::XMVECTOR vUp = DirectX::XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f);
    m_view = DirectX::XMMatrixLookAtLH(vEye, vTarget, vUp);
}