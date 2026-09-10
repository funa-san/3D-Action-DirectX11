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
#include "Texture2D.h"
#include "GameSceneUI.h"
#include "SceneTransitionData.h" // TitleToLobbyData のために追加

#include <vector>
#include <map>
#include <memory>
#include <string>

// 前方宣言
class CarController;

/**
 * @class GameScene
 * @brief ゲーム本編（レース）の進行、物理演算、通信同期、描画を統括するシーンクラス
 * @details
 * 単一責任の原則（SRP）に基づき、肥大化しがちなシーンの初期化と更新処理を
 * 「物理」「ステージ」「プレイヤー」「カメラ」「ネットワーク・当たり判定」の役割ごとに分割
 */
class GameScene : public Scene
{
private:
    std::shared_ptr<CarController> m_carController; ///< プレイヤーが操作する自車のコントローラー

    // カメラが追いかけるための車体オブジェクトのポインタ
    GameObject* m_playerCarObject = nullptr;

    // カメラ関連
    std::unique_ptr<GameObject> m_cameraObject;
    std::shared_ptr<CameraComponent> m_cameraComp;
    DirectX::XMFLOAT3 m_cameraEye = { 0.0f, 10.0f, -500.0f };
    DirectX::XMFLOAT3 m_cameraTarget = { 0.0f, 0.0f, 0.0f };
    float m_cameraDistance = 400.0f; ///< JSONから読み込んだカメラ距離
    float m_cameraHeight = 120.0f;   ///< JSONから読み込んだカメラ高さ

    // ゲームバランス用定数
    static constexpr float MAX_SPEED_KMH = 220.0f;
    static constexpr float ACCELERATION_CURVE = 0.04f;

    // 設定・保存関連
    const std::string m_savePath = "Asset/Config/transform.json";
    std::map<std::string, TransformData> m_objectTransforms;
    TransformData m_allOffset;

    // オブジェクト管理
    std::vector<std::unique_ptr<GameObject>> m_gameObjects;
    StageManager m_stageManager;

    // 行列
    DirectX::XMMATRIX m_world;
    DirectX::XMMATRIX m_view;
    DirectX::XMMATRIX m_proj;

    // デバイス保持（エディタでの生成用）
    ID3D11Device* m_pDevice = nullptr;

    DebugUIManager m_debugUIManager;
    RaceManager m_raceManager;

    // UI用のテクスチャ
    std::unique_ptr<Texture2D> m_uiRank;
    std::unique_ptr<GameSceneUI> m_gameUI;

    // 進行制御用フラグ・タイマー
    bool m_isFirstFrame = true;     ///< 再プレイ時のバグを防ぐための初回起動フラグ
    float m_localGoalTimer = -1.0f; ///< 自分の画面のGOALアニメーション用タイマー

    // リザルト後の選択UI用
    int m_resultCursorIndex = 0;
    bool m_stickMoved = false;

    // スモークの発生量をフレームレートに依存させないための蓄積値
    float m_smokeEmitAccumulator = 0.0f;
    bool  m_smokeEmitLeft = true;

    // --------------------------------------------------------
    // 役割ごとに分割した初期化関数群
    // --------------------------------------------------------
    /**
     * @brief スカイドームとマップ（ステージマネージャー）のロードと初期化を行う
     */
    void InitStage();

    /**
     * @brief プレイヤーの車（CarController）の生成と初期配置の設定を行う
     */
    void InitPlayer();

    /**
     * @brief 追従カメラの生成と、JSON設定に基づく初期パラメータの設定を行う
     */
    void InitCamera();

    /**
     * @brief スピードメーターなどの2D UIコンポーネントの初期化を行う
     */
    void InitUI();

    // --------------------------------------------------------
    // 役割と状態ごとに分割した更新関数群
    // --------------------------------------------------------
    /**
     * @brief プレイヤー入力の適用、車の挙動更新、およびレース状況の判定を行う
     * @param dt デルタタイム
     */
    void UpdatePlayer(float dt);

    /**
     * @brief 同期待ち状態（WaitSync）のロジックを処理する
     * @param dt デルタタイム
     */
    void ProcessWaitSyncState(float dt);

    /**
     * @brief カウントダウン状態（Countdown）のロジックを処理する
     * @param dt デルタタイム
     */
    void ProcessCountdownState(float dt);

    /**
     * @brief GO表示状態（Go）のロジックを処理する
     * @param dt デルタタイム
     */
    void ProcessGoState(float dt);

    /**
     * @brief ランキング表示状態（Ranking）のスキップロジックを処理する
     */
    void ProcessRankingState();

    /**
     * @brief リザルト画面の選択（ResultSelect）とシーン遷移のロジックを処理する
     */
    void ProcessResultSelectState();

    /**
     * @brief レース中の完走判定やAIへの切り替えなどの共通ロジックを処理する
     * @param currentState 現在のレースステート
     */
    void ProcessRaceTransitionLogic(RaceState currentState);

    /**
     * @brief ネットワークを介した他車との同期と、自車との当たり判定・ノックバック処理を行う
     */
    void UpdateNetworkAndCollision();

    /**
     * @brief カメラの追従計算と、UI（スピードメーター等）の数値を最新の状態に更新する
     */
    void UpdateCameraAndUI();

public:
    virtual ~GameScene();

    /**
     * @brief シーンの初期化処理
     * @param device DirectX11デバイス
     */
    void Init(ID3D11Device* device) override;

    /**
     * @brief シーンの毎フレームの更新処理
     */
    void Update() override;

    /**
     * @brief ドリフト中に後輪からスモークを発生させる
     */
    void UpdateTireSmoke(float dt);

    /**
     * @brief 指定したローカルオフセットのパーツのワールド座標を求める
     */
    DirectX::XMFLOAT3 GetPartWorldPos(const TransformData& localTransform) const;

    /**
     * @brief シーンの描画処理
     * @param context DirectX11デバイスコンテキスト
     */
    void Draw(ID3D11DeviceContext* context) override;
    void DrawUI(ID3D11DeviceContext* context) override;
};