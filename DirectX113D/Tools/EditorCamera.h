#pragma once
#include <DirectXMath.h>

class GameObject;

class EditorCamera {
private:
    DirectX::XMFLOAT3 m_eye;    // 視点
    DirectX::XMFLOAT3 m_target; // 注視点
    DirectX::XMMATRIX m_view;
    DirectX::XMMATRIX m_proj;

public:
    EditorCamera(float width, float height);
    void UpdateForEditor(const DirectX::XMFLOAT3& eye, const DirectX::XMFLOAT3& target);

    DirectX::XMMATRIX GetView() const { return m_view; }
    DirectX::XMMATRIX GetProj() const { return m_proj; }

    DirectX::XMFLOAT3& GetEye() { return m_eye; }
    DirectX::XMFLOAT3& GetTarget() { return m_target; }
};