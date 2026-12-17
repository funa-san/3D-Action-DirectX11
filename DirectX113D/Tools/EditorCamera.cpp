#include "Tools/EditorCamera.h"
#include "Engine/Object/GameObject.h"

EditorCamera::EditorCamera(float width, float height)
{
    m_eye = { 0, 100, -500 };
    m_target = { 0, 0, 0 };
    // 透視投影行列の作成
    m_proj = DirectX::XMMatrixPerspectiveFovLH(DirectX::XMConvertToRadians(45.0f), width / height, 1.0f, 20000.0f);
}

void EditorCamera::UpdateForEditor(const DirectX::XMFLOAT3& eye, const DirectX::XMFLOAT3& target)
{
    m_eye = eye;
    m_target = target;
    DirectX::XMVECTOR vEye = DirectX::XMLoadFloat3(&m_eye);
    DirectX::XMVECTOR vTarget = DirectX::XMLoadFloat3(&m_target);
    DirectX::XMVECTOR vUp = DirectX::XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f);
    m_view = DirectX::XMMatrixLookAtLH(vEye, vTarget, vUp);
}