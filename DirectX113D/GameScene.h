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
#include "RemoteCarManager.h"
#include "RemoteCarCollision.h"
#include "PredictionCompareDemo.h"
#include "TransformData.h"
#include "DebugUIManager.h"
#include "RaceManager.h"
#include "RaceFlowController.h"
#include "GameSceneUI.h"
#include "SceneTransitionData.h"
#include "FixedStepTimer.h"
#include "ReplayRecorder.h"
#include "ItemBoxField.h"
#include "ItemSlot.h"
#include "OilSpots.h"
#include "OilRenderer.h"

#include <vector>
#include <map>
#include <memory>
#include <random>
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
    // 見せるモードでは右のパネルを出さないので、ゲーム画面を横いっぱいに使う
    float GetEditorPanelWidth() const override { return m_isShowMode ? 0.0f : m_debugUIManager.GetPanelWidth(); }

private:
    static constexpr float MAX_SPEED_KMH = 220.0f;     ///< 速度表示の上限
    static constexpr float ACCELERATION_CURVE = 0.04f; ///< 速度表示の立ち上がり
    static constexpr uint32_t ITEM_NOTICE_SHOW_MS = 2500; ///< 「届いた順なら○P、触った時刻で○P」を出しておく時間
    static constexpr uint32_t OIL_NOTICE_SHOW_MS = 1500;  ///< 「スピン！」「○P がスピン！」を出しておく時間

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
    RemoteCarManager m_remoteCars; ///< 他車（届いた状態を反映して描く。通信の層からはゲームの型だけを受け取る）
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

    // ---- リプレイ ----
    ReplayRecorder m_replayRecorder; ///< 自車の物理の結果と、届いた他車のパケットを集める
    bool m_isReplaySaved = false;    ///< このレースの記録をファイルに書いたか（2回書かないように）
    bool m_isShowMode = false;       ///< 見せるモード（F2）。開発用の窓とパネルを全部隠す（審査やデモ用）
    PredictionCompareDemo m_compareDemo; ///< 先読みの見比べ（F3。bot の本当の位置を薄い車で重ね、1〜4 で方式を切り替える）

    /// @brief 左上の順位表に渡す並び（自分と他車を進行度の順に並べる。RaceManager::CalculateRank と同じ決め方）
    void UpdateStandingsUI();

    // ---- アイテム ----
    ItemBoxField m_itemBoxes; ///< コースに置いた箱（置き場所・見えているか・触れたか）
    ItemSlot m_itemSlot;      ///< 自車の持ち物（取得中・持っている・取られた）

    /// @brief 「届いた順なら○P、触った時刻で○P」のお知らせ（時刻で決めたことで、取った人が変わった時だけ出す）
    struct ItemDecisionNotice
    {
        int winnerSlot = 0;       ///< 取った人（何P。1始まり）
        int firstArrivedSlot = 0; ///< 届いた順なら取っていた人（何P。1始まり）
        uint32_t untilLocalMs = 0;///< 出しておく時刻
    };
    std::optional<ItemDecisionNotice> m_itemNotice;

    // ---- オイル ----
    OilSpots m_oils;             ///< コースに置かれたオイル（自分が置いたもの・届いたもの。踏んだかもここで調べる）
    OilRenderer m_oilRenderer;   ///< オイルの見た目
    uint8_t m_oilPlaceSeq = 0;   ///< 自分が置いたオイルに付ける番号（サーバーの返事と結び付ける）
    std::mt19937 m_soloDice{ std::random_device{}() }; ///< ソロで箱から何が出るかを決める（オンラインはサーバーが決める）

    /// @brief 「スピン！」「○P がスピン！」のお知らせ
    struct OilNotice
    {
        int victimSlot = 0;        ///< 滑った人（何P。1始まり。0 なら自分）
        uint32_t untilLocalMs = 0; ///< 出しておく時刻
    };
    std::optional<OilNotice> m_oilNotice;

    // ---- 初期化 ----
    void InitStage();  ///< スカイボックスとコースを読み込む
    void InitPlayer(); ///< 自車を生成してスタート位置に置く
    void InitCamera(); ///< 追従カメラを生成する
    void InitUI();     ///< 2D UIとデバッグUIを準備する

    // ---- 更新 ----
    // 1フレームの流れ：スタートの進行 → 受信 → 物理 → 周回・順位の判定 → 送信 → 表示
    // それぞれがすぐ結果を使えるように並べている

    /**
     * @brief スタートの演出・GO・ゴールの演出・結果の画面を進める（物理の前）
     * @details GO で操作を受け付け始めるので、そのフレームの物理から操作が効くように物理の前に置く
     * @param dt フレームの経過時間
     */
    void UpdateRaceFlow(float dt);

    /**
     * @brief GO の時刻を記録の基準にし、結果の画面で頼まれたらリプレイを開く（レースの進行の後）
     */
    void UpdateReplay();

    /// @brief ここまでの記録をファイルに書いてから、リプレイのシーンへ切り替える
    void OpenReplay();

    /**
     * @brief 記録をファイルに書く（このレースで1回だけ）
     * @param data 書く記録
     */
    void SaveReplay(const ReplayData& data);

    /// @brief 他車の状態を受信して反映する（物理の前。衝突判定で他車の最新の状態を使う）
    void ReceiveNetwork();

    /**
     * @brief 箱を戻す・取得中のゲージを進める・持っているアイテムを使う（物理の前。使ったダッシュがこのフレームの物理から効く）
     * @param frameNowMs このフレームの現在時刻
     */
    void UpdateItems(uint32_t frameNowMs);

    /**
     * @brief 物理の1ステップで箱に触れたかを調べ、触れたら仮に取った表示にする
     * @param from ステップの前の自車の位置（XZ）
     * @param step このステップの時間と、表す時刻
     */
    void CheckItemTouch(const DirectX::XMFLOAT2& from, const FixedStepInfo& step);

    /**
     * @brief サーバーが決めた取り合いの結果を、箱と持ち物に反映する（仮に取った表示を確定、または取り消す）
     * @param outcome 結果（時刻はローカル時刻に直してある）
     * @param nowLocalMs 今のローカル時刻
     */
    void ApplyItemOutcome(const ItemOutcome& outcome, uint32_t nowLocalMs);

    /**
     * @brief 持っているオイルを車の後ろに置く（自分の画面にはすぐ出し、オンラインならサーバーに伝える）
     * @param nowLocalMs 置いたローカル時刻
     */
    void PlaceOil(uint32_t nowLocalMs);

    /**
     * @brief 物理の1ステップでオイルを踏んだかを調べ、踏んだらスピンを始める（自分の画面で決める）
     * @param step このステップの時間と、表す時刻
     */
    void CheckOilHit(const FixedStepInfo& step);

    /**
     * @brief 届いたオイルの知らせを反映する（置かれたオイルを出す・自分のオイルで誰かが滑ったら知らせる）
     * @param nowLocalMs 今のローカル時刻
     */
    void ApplyOilUpdates(uint32_t nowLocalMs);

    /// @brief アイテムを使えるか（オンラインは、時計合わせが済んでから。触れた時刻をサーバー時刻に直せないため）
    bool AreItemsEnabled() const;

    /**
     * @brief 自車の物理と他車との衝突を固定60Hzで進める
     * @param dt フレームの経過時間
     * @param frameNowMs このフレームの現在時刻（各ステップの時刻を決める）
     */
    void UpdatePhysics(float dt, uint32_t frameNowMs);

    /**
    * @brief 周回・ゴール・順位を判定する（物理の後。このフレームの物理の結果で判定する）
    * @param dt フレームの経過時間
    */
    void UpdateRaceJudge(float dt);

    /// @brief 自車の状態を送る（周回の判定の後。位置と進行度を同じ物理の結果からそろえて送る）
    void SendLocalCar();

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