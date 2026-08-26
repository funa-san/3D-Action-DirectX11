/**
 * @file CameraComponent.h
 * @brief 特定のターゲットを滑らかに追従するカメラのコンポーネント
 */
#pragma once
#include "Component.h"
#include <DirectXMath.h>

class GameObject;

class CameraComponent : public Component
{
private:
    DirectX::XMFLOAT3 m_eye;    // カメラの現在位置（視点）
    DirectX::XMFLOAT3 m_target; // 注視点の現在位置
    DirectX::XMMATRIX m_view = DirectX::XMMatrixIdentity();  // ビュー行列
    DirectX::XMMATRIX m_proj = DirectX::XMMatrixIdentity();   // プロジェクション行列

    float m_distance = 600.0f;
    float m_height = 200.0f;
    float m_smooth = 0.1f;      // 追従の滑らかさ（Lerpの補間係数）
    float m_currentYaw = 0.0f;

    // 演出モードかどうかのフラグ
    bool m_isCinematicMode = false;

    // --- 追従対象のデータへのポインタ ---
    GameObject* m_followTarget = nullptr;
    const float* m_pBaseRotY = nullptr;
    const float* m_pLocalRotY = nullptr;

public:
    void InitCamera(float width, float height);
    void SetFollowTarget(GameObject* target, const float* baseRotY, const float* localRotY);
    void Update() override;

    /**
     * @brief エディタ等で外部からカメラ位置を直接上書きするための関数
     */
    void UpdateForEditor(const DirectX::XMFLOAT3& eye, const DirectX::XMFLOAT3& target);

    DirectX::XMMATRIX GetView() const { return m_view; }
    DirectX::XMMATRIX GetProj() const { return m_proj; }
    DirectX::XMFLOAT3& GetEye() { return m_eye; }
    DirectX::XMFLOAT3& GetTarget() { return m_target; }
    float& GetDistance() { return m_distance; }
    float& GetHeight() { return m_height; }
    void SetView(DirectX::XMMATRIX view) { m_view = view; }

    // 演出モードの切り替えと、目標座標の設定
    void SetCinematicMode(bool enable) { m_isCinematicMode = enable; }
    bool IsCinematicMode() const { return m_isCinematicMode; }
    /**
      * @brief カメラの現在の回転角度（Yaw）を強制的に上書きする
      */
    void SetCurrentYaw(float yaw) { m_currentYaw = yaw; }

    /**
     * @brief 目標の座標と角度へ、補間を無視して一瞬でワープする
     * @details シーン開始時にカメラが遠くから飛んでくるバグを防ぎます。
     */
    void SnapToTarget();
};