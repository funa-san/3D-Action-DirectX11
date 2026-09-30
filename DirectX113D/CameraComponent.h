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
    DirectX::XMMATRIX m_proj = DirectX::XMMatrixIdentity();  // プロジェクション行列

    float m_distance = 600.0f;  // 停止時の基準距離（JSONとデバッグUIから調整する）
    float m_height = 200.0f;
    float m_currentYaw = 0.0f;

    // 速さに応じて伸び縮みする、実際に使っている距離
    float m_currentDistance = 0.0f;

    // 前フレームの追従対象の位置（速さを求めるために使う）
    DirectX::XMFLOAT3 m_prevFollowPos = { 0.0f, 0.0f, 0.0f };
    bool m_hasPrevFollowPos = false;

    // 演出モードかどうかのフラグ
    bool m_isCinematicMode = false;

    // --- 追従対象のデータへのポインタ ---
    GameObject* m_followTarget = nullptr;
    const float* m_pBaseRotY = nullptr;
    const float* m_pLocalRotY = nullptr;

    /**
     * @brief 現在のヨーと距離から、視点・注視点・ビュー行列を組み立てる
     * @param followPos 追従対象の位置
     */
    void ApplyView(const DirectX::XMFLOAT3& followPos);

public:
    /**
     * @brief 透視投影の行列を作る
     * @param width 画面の幅（縦横比に使う）
     * @param height 画面の高さ
     */
    CameraComponent(float width, float height);

    void SetFollowTarget(GameObject* target, const float* baseRotY, const float* localRotY);
    void Update() override;

    /**
     * @brief エディタ等で外部からカメラ位置を直接上書きするための関数
     */
    void UpdateForEditor(const DirectX::XMFLOAT3& eye, const DirectX::XMFLOAT3& target);

    DirectX::XMMATRIX GetView() const { return m_view; }
    DirectX::XMMATRIX GetProj() const { return m_proj; }
    DirectX::XMFLOAT3& GetEye() { return m_eye; }
    const DirectX::XMFLOAT3& GetEye() const { return m_eye; }
    DirectX::XMFLOAT3& GetTarget() { return m_target; }
    const DirectX::XMFLOAT3& GetTarget() const { return m_target; }
    float& GetDistance() { return m_distance; }
    float GetDistance() const { return m_distance; }
    float& GetHeight() { return m_height; }
    float GetHeight() const { return m_height; }
    void SetView(DirectX::XMMATRIX view) { m_view = view; }

    // 演出モードの切り替え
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