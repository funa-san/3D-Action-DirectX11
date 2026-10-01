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
#include "RemoteCarCollision.h"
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

    CarController* m_carController = nullptr; ///< 自車を動かす部品（持ち主は自車の GameObject）
    GameObject* m_playerCarObject = nullptr;  ///< 自車（1台 = 1つの GameObject。カメラの追従先）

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
    FixedStepTimer m_fixedStep;        ///< 物理を固定間隔で回すタイマー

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

    /// @brief 自車の状態を送り、他車の状態を受信して反映する
    void UpdateNetwork();

    /**
     * @brief 自車の物理と他車との衝突を固定60Hzで進める
     * @param dt フレームの経過時間
     * @param frameNowMs このフレームの現在時刻（各ステップの時刻を決める）
     */
    void UpdatePhysics(float dt, uint32_t frameNowMs);

    /**
     * @brief 物理ステップの間を補間した姿勢で、見た目を更新する
     * @details 自車も他車も「今 − 1ステップ」の時刻で描く（そろえないと、他車との並びがずれる）
     * @param frameNowMs このフレームの現在時刻
     */
    void UpdateVisuals(uint32_t frameNowMs);

    /// @brief カメラの追従とUIの数値を更新する
    void UpdateCameraAndUI();

    /**
     * @brief ドリフト中に後輪からスモークを出す
     * @param dt フレームの経過時間
     */
    void UpdateTireSmoke(float dt);

    /**
      * @brief パーツのワールド座標を求める
      * @param localTransform パーツのローカル姿勢
      * @param carPose 車全体の姿勢（表示用の姿勢を渡す）
      * @return ワールド座標
      */
    DirectX::XMFLOAT3 GetPartWorldPos(const TransformData& localTransform, const TransformData& carPose) const;
};