#pragma once
#include "Component.h"
#include <DirectXMath.h>

// 前方宣言
class GameObject;

/**
 * @class CameraComponent
 * @brief 特定のターゲットを滑らかに追従するカメラのコンポーネント
 * @details
 * アタッチされたGameObjectを「カメラの視点」として機能させます。
 * 内部でビュー行列とプロジェクション行列を計算・保持し、シーン全体の描画に提供します。
 */
class CameraComponent : public Component
{
private:
    DirectX::XMFLOAT3 m_eye;    // カメラの現在位置（視点）
    DirectX::XMFLOAT3 m_target; // 注視点の現在位置
    DirectX::XMMATRIX m_view;   // ビュー行列
    DirectX::XMMATRIX m_proj;   // プロジェクション行列

    float m_distance = 600.0f;  // ターゲットからの基本距離
    float m_height = 200.0f;    // ターゲットからの基本高さ
    float m_smooth = 0.1f;      // 追従の滑らかさ（Lerpの係数）

    float m_currentYaw = 0.0f;  ///< カメラ自身の現在のY軸回転角度

    // --- 追従対象のデータへのポインタ ---
    GameObject* m_followTarget = nullptr; // 追従対象のオブジェクト
    const float* m_pBaseRotY = nullptr;   // ターゲットの全体Y回転へのポインタ
    const float* m_pLocalRotY = nullptr;  // ターゲットのローカルY回転へのポインタ

public:
    /**
     * @brief 画面サイズに基づく投影行列の初期化
     * @param width 画面の幅
     * @param height 画面の高さ
     */
    void InitCamera(float width, float height);

    /**
     * @brief 追従するターゲットと、回転角度の参照先をセットする
     * @param target 追従対象となるGameObject
     * @param baseRotY 車両の全体オフセットのY回転のポインタ
     * @param localRotY 車両モデル自身のローカルY回転のポインタ
     */
    void SetFollowTarget(GameObject* target, const float* baseRotY, const float* localRotY);

    /**
     * @brief カメラの座標とビュー行列の更新処理
     */
    void Update() override;

    /**
     * @brief エディタ用など、外部からカメラ位置を直接上書きする場合の関数
     * @param eye 新しい視点座標
     * @param target 新しい注視点座標
     */
    void UpdateForEditor(const DirectX::XMFLOAT3& eye, const DirectX::XMFLOAT3& target);

    // ゲッター・セッター
    DirectX::XMMATRIX GetView() const { return m_view; }
    DirectX::XMMATRIX GetProj() const { return m_proj; }

    DirectX::XMFLOAT3& GetEye() { return m_eye; }
    DirectX::XMFLOAT3& GetTarget() { return m_target; }

    float& GetDistance() { return m_distance; }
    float& GetHeight() { return m_height; }

    void SetView(DirectX::XMMATRIX view) { m_view = view; }
};