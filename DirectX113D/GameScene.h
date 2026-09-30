/**
 * @file GameScene.h
 * @brief レース本編のシーン
 */
#pragma once

#include "Scene.h"
#include "Model.h"
#include "GameObject.h"
#include "StageObject.h"
#include "StageManager.h"
#include "CameraComponent.h"
#include "SkyBox.h"
#include "MultiplayerManager.h"
#include "NetworkCollisionManager.h"
#include "TransformData.h"
#include "DebugUIManager.h"
#include "RaceManager.h"
#include "RaceFlowController.h"
#include "GameSceneUI.h"
#include "SceneTransitionData.h"
#include "FixedStepTimer.h"

#include <vector>
#include <map>
#include <memory>
#include <string>

class CarController;

/**
 * @class GameScene
 * @brief レース本編の進行・物理・通信・描画をまとめるシーン
 * @details 更新は「レース進行 → 通信 → 物理（固定60Hz）→ 見た目の補間 → カメラとUI」の順に行う
 */
class GameScene : public Scene
{
public:
    virtual ~GameScene();

    /**
     * @brief シーンを初期化する
     * @param device D3D11デバイス
     */
    void Init(ID3D11Device* device) override;

    /// @brief 1フレーム分更新する
    void Update() override;

    /// @brief 3Dを描画する
    void Draw(ID3D11DeviceContext* context) override;

    /// @brief 2D UIを描画する
    void DrawUI(ID3D11DeviceContext* context) override;

    /// @brief 右側の Inspector が使っている幅（リリースビルドでは描かないので 0）
    float GetEditorPanelWidth() const override { return m_debugUIManager.GetPanelWidth(); }

private:
    static constexpr float MAX_SPEED_KMH = 220.0f;     ///< 速度表示の上限
    static constexpr float ACCELERATION_CURVE = 0.04f; ///< 速度表示の立ち上がり

    std::shared_ptr<CarController> m_carController; ///< 自車
    GameObject* m_playerCarObject = nullptr;        ///< 自車の車体（カメラの追従先）

    // ---- カメラ ----
    std::unique_ptr<GameObject> m_cameraObject;
    CameraComponent* m_cameraComp = nullptr; ///< カメラ（持ち主はカメラの GameObject）
    DirectX::XMFLOAT3 m_cameraEye = { 0.0f, 10.0f, -500.0f };
    DirectX::XMFLOAT3 m_cameraTarget = { 0.0f, 0.0f, 0.0f };
    float m_cameraDistance = 400.0f; ///< JSONから読み込んだカメラ距離
    float m_cameraHeight = 120.0f;   ///< JSONから読み込んだカメラ高さ

    // ---- 姿勢 ----
    const std::string m_savePath = "Asset/Config/transform.json";
    std::map<std::string, TransformData> m_objectTransforms; ///< 車パーツの基準姿勢
    TransformData m_allOffset;         ///< 物理が動かす自車の姿勢（判定・通信はこちらを使う）
    TransformData m_prevPhysicsOffset; ///< 直前の物理ステップの姿勢（補間の起点）
    TransformData m_renderOffset;      ///< 表示用の姿勢（2つの物理ステップの間を補間したもの）
    FixedStepTimer m_fixedStep;        ///< 物理を固定間隔で回すタイマー

    // std::map は要素を追加してもポインタが無効にならないので、Init時にアドレスを控えておく
    TransformData* m_pTransCar = nullptr;
    TransformData* m_pTransFL = nullptr;
    TransformData* m_pTransFR = nullptr;
    TransformData* m_pTransRL = nullptr;
    TransformData* m_pTransRR = nullptr;

    // ---- オブジェクト ----
    std::vector<std::unique_ptr<GameObject>> m_gameObjects;
    StageManager m_stageManager;

    DirectX::XMMATRIX m_view;
    DirectX::XMMATRIX m_proj;
    ID3D11Device* m_pDevice = nullptr;

    DebugUIManager m_debugUIManager;
    RaceManager m_raceManager;
    RaceFlowController m_raceFlow;       ///< カウントダウン・ゴール演出・リザルト選択
    std::unique_ptr<GameSceneUI> m_gameUI;
    GameSceneUIEditor m_gameUIEditor;    ///< UI調整用のエディタ

    float m_smokeEmitAccumulator = 0.0f; ///< スモークの発生量をフレームレートに依存させないための蓄積値
    bool  m_smokeEmitLeft = true;        ///< 次にスモークを出すのが左後輪か

    // ---- 初期化 ----
    void InitStage();  ///< スカイボックスとコースを読み込む
    void InitPlayer(); ///< 自車を生成してスタート位置に置く
    void InitCamera(); ///< 追従カメラを生成する
    void InitUI();     ///< 2D UIとデバッグUIを準備する

    // ---- 更新 ----
    /**
     * @brief 周回判定とレース進行を更新する
     * @param dt フレームの経過時間
     */
    void UpdateRace(float dt);

    /// @brief 自車の状態を送り、他車を受信して「今」の位置へ進める
    void UpdateNetwork();

    /**
     * @brief 自車の物理と他車との衝突を固定60Hzで進める
     * @param dt フレームの経過時間
     */
    void UpdatePhysics(float dt);

    /// @brief 物理ステップの間を補間した姿勢で、見た目を更新する
    void UpdateVisuals();

    /// @brief カメラの追従とUIの数値を更新する
    void UpdateCameraAndUI();

    /**
     * @brief ドリフト中に後輪からスモークを出す
     * @param dt フレームの経過時間
     */
    void UpdateTireSmoke(float dt);

    /**
     * @brief パーツのワールド座標を求める（表示用の姿勢を使う）
     * @param localTransform パーツのローカル姿勢
     * @return ワールド座標
     */
    DirectX::XMFLOAT3 GetPartWorldPos(const TransformData& localTransform) const;
};