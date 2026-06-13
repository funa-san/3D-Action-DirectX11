#pragma once
#include <DirectXMath.h>

class GameObject;

class Camera {
private:
    DirectX::XMFLOAT3 m_eye;    // 視点
    DirectX::XMFLOAT3 m_target; // 注視点
    DirectX::XMMATRIX m_view;
    DirectX::XMMATRIX m_proj;

    // 追従の設定
    float m_distance = 600.0f; // 車からの距離
    float m_height = 200.0f;   // カメラの高さ
    float m_smooth = 0.1f;     // 追従の滑らかさ 

    float m_currentYaw = 0.0f; // カメラ自身の現在の角度

public:
    Camera(float width, float height);
    void Update(const GameObject& target, float carYawRad);
    // エディタ用のカメラ行列更新
    void UpdateForEditor(const DirectX::XMFLOAT3& eye, const DirectX::XMFLOAT3& target);

    // 行列取得
    DirectX::XMMATRIX GetView() const { return m_view; }
    DirectX::XMMATRIX GetProj() const { return m_proj; }

    // ImGui連携やJSON保存用に生データへの参照
    DirectX::XMFLOAT3& GetEye() { return m_eye; }
    DirectX::XMFLOAT3& GetTarget() { return m_target; }
    // 設定値への参照を取得
    float& GetDistance() { return m_distance; }
    float& GetHeight() { return m_height; }
    // ビュー行列を外部からセット
    void SetView(DirectX::XMMATRIX view) { m_view = view; }
};