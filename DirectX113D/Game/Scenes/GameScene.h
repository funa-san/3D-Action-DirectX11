/**
 * @file GameScene.h
 * @brief レース本編のシーン
 */
#pragma once

#include "Engine/Scene/Scene.h"
#include "Engine/Graphics/Model/Model.h"
#include "Engine/Object/GameObject.h"
#include "Game/Stage/StageObject.h"
#include "Game/Stage/StageManager.h"
#include "Engine/Graphics/Camera/Camera.h"
#include "Engine/Graphics/Model/SkyBox.h"
#include "Network/Session/IRaceNetwork.h"
#include "Game/RemoteCar/RemoteCarManager.h"
#include "Game/RemoteCar/RemoteCarCollision.h"
#include "Game/RemoteCar/PredictionCompareDemo.h"
#include "Game/RemoteCar/RemoteCarSounds.h"
#include "Game/RemoteCar/SoundCheckPanel.h"
#include "Game/Bot/BotViewWindow.h"
#include "Engine/Utility/TransformData.h"
#include "Game/Debug/RaceDebugOverlay.h"
#include "Game/Race/RaceManager.h"
#include "Game/Scenes/RaceFlowController.h"
#include "Game/UI/GameSceneUI.h"
#include "Game/Scenes/SceneTransitionData.h"
#include "Engine/Core/FixedStepTimer.h"
#include "Game/Replay/ReplayRecorder.h"
#include "Game/Item/RaceItemController.h"
#include "Game/Car/CarEffects.h"

#include <array>
#include <vector>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>

class CarController;

/**
 * @class GameScene
 * @brief レース本編の進行・物理・通信・描画をまとめるシーン
 * @details
 * 更新は「レース進行 → 通信 → 物理（固定60Hz）→ 見た目の補間 → カメラとUI」の順に行う。
 * 通信は IRaceNetwork（Scene::RaceNetwork）だけを使い、具体的な通信のクラスは知らない。
 * アイテムとオイルは RaceItemController に任せ、このシーンは呼ぶ順番だけを決める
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
    void Update(float dt) override;

    /// @brief 3Dを描画する
    void Draw(ID3D11DeviceContext* context) override;

    /// @brief 2D UIを描画する
    void DrawUI(ID3D11DeviceContext* context) override;

    /// @brief bot の視点のウィンドウを描画する（F7 で開いている間だけ）
    void DrawSubWindows(ID3D11DeviceContext* context) override;

    /// @brief 右側の Inspector が使っている幅（リリースビルドでは描かないので 0）
    // 見せるモードでは右のパネルを出さないので、ゲーム画面を横いっぱいに使う
    float GetEditorPanelWidth() const override { return (m_isShowMode || !m_debugOverlay) ? 0.0f : m_debugOverlay->GetPanelWidth(); }

private:
    static constexpr float MAX_SPEED_KMH = 220.0f;     ///< 速度表示の上限
    static constexpr float ACCELERATION_CURVE = 0.04f; ///< 速度表示の立ち上がり

    CarController* m_carController = nullptr; ///< 自車を動かす部品（持ち主は自車の GameObject）
    GameObject* m_playerCarObject = nullptr;  ///< 自車（1台 = 1つの GameObject。カメラの追従先）

    std::unique_ptr<SkyBox> m_skyBox; ///< 空（持ち主はこのシーン。地面の後、車の前に描く）

    // ---- カメラ ----
    std::unique_ptr<Camera> m_camera; ///< 自車を追うカメラ（持ち主はこのシーン。部品が1つだけなので GameObject にしない）
    DirectX::XMFLOAT3 m_cameraEye = { 0.0f, 10.0f, -500.0f }; ///< JSONから読み込んだカメラの位置（追従を始める前の初期値）
    DirectX::XMFLOAT3 m_cameraTarget = { 0.0f, 0.0f, 0.0f };  ///< JSONから読み込んだ注視点（追従を始める前の初期値）
    float m_cameraDistance = 400.0f; ///< JSONから読み込んだカメラ距離
    float m_cameraHeight = 120.0f;   ///< JSONから読み込んだカメラ高さ

    // ---- 姿勢 ----
    const std::string m_savePath = "Asset/Config/transform.json"; ///< 車のパーツの姿勢とカメラの設定のファイル
    std::map<std::string, TransformData> m_objectTransforms; ///< 車パーツの基準姿勢
    TransformData m_allOffset;         ///< 物理が動かす自車の姿勢（判定・通信はこちらを使う）
    FixedStepTimer m_fixedStep;        ///< 物理を固定間隔で回すタイマー

    /// @brief このフレームで進めた物理の1ステップの結果（送るかどうかを、ステップごとに決めるため）
    struct PhysicsStepResult
    {
        TransformData pose;      ///< 押し戻しまで終わった姿勢
        uint32_t timeMs = 0;     ///< このステップの時刻
        float velX = 0.0f;       ///< 速度X（1フレームあたり）
        float velZ = 0.0f;       ///< 速度Z（1フレームあたり）
        CarInputState input;     ///< このステップで使った操作
    };
    std::array<PhysicsStepResult, FixedStepTimer::MAX_STEPS_PER_FRAME> m_frameSteps{}; ///< このフレームのステップの結果
    int m_frameStepCount = 0;                                                          ///< m_frameSteps に入っている数

    // ---- オブジェクト ----
    std::vector<std::unique_ptr<GameObject>> m_gameObjects; ///< 自車と背景（持ち主はこのシーン。Update と Draw を毎フレーム呼ぶ）
    RemoteCarManager m_remoteCars; ///< 他車（届いた状態を反映して描く。通信の層からはゲームの型だけを受け取る）
    std::unique_ptr<RemoteCarSounds> m_remoteCarSounds; ///< 他車の走行音（届いている操作と描いている位置から、距離と左右で鳴らす）
    static constexpr float SOUND_NOTICE_SEC = 3.0f;     ///< 音を切り替えた時に、設定を画面に出しておく時間
    float m_soundNoticeSec = 0.0f;                      ///< 音の設定を画面に出しておく残りの時間
    bool m_wasBgmEnabled = true;                        ///< 前のフレームの BGM の設定（F5 で変わったのを見つける）
    SoundCheckPanel m_soundCheck;                       ///< 音の同期の確認（F6。bot がその場で音を出し、音量を並べて見る）
    static constexpr size_t MAX_BOT_VIEWS = 3;          ///< bot の視点のウィンドウの数の上限（bot は最大3台なので、全員を同時に見られる）
    std::vector<std::unique_ptr<BotViewWindow>> m_botViews; ///< bot の視点のウィンドウ（F7 で1つずつ開く。1つに1台）
    StageManager m_stageManager;   ///< コース（道路・縁石・中心線。周回の判定にも使う）

    DirectX::XMMATRIX m_view;          ///< このフレームのビュー行列
    DirectX::XMMATRIX m_proj;          ///< このフレームのプロジェクション行列
    ID3D11Device* m_pDevice = nullptr; ///< モデルの読み込みと、次のシーンの初期化に使うデバイス

    std::unique_ptr<IRaceDebugOverlay> m_debugOverlay; ///< 開発用の画面（開発ツールを入れないビルドでは空）
    RaceManager m_raceManager;           ///< 周回・ゴール・順位の判定
    RaceFlowController m_raceFlow;       ///< カウントダウン・ゴール演出・リザルト選択
    std::unique_ptr<GameSceneUI> m_gameUI; ///< HUD（速度・周回・順位・アイテム）

    // ---- ドリフトの演出 ----
    CarEffects m_carEffects; ///< 後輪のタイヤスモークと、道に残るタイヤ痕（いつ・どこに出すかを決める）
    std::vector<OtherCarEffectSource> m_otherCarEffects; ///< 演出に渡す他車の姿勢（毎フレーム使い回す）

    // ---- リプレイ ----
    ReplayRecorder m_replayRecorder; ///< 自車の物理の結果と、届いた他車のパケットを集める
    bool m_isReplaySaved = false;    ///< このレースの記録をファイルに書いたか（2回書かないように）
    bool m_isShowMode = false;       ///< 見せるモード（F2）。開発用の窓とパネルを全部隠す（審査やデモ用）
    uint32_t m_frameNowMs = 0;       ///< このフレームの時刻（Update で1回だけ読み、Draw と DrawUI でも使う）
    PredictionCompareDemo m_compareDemo; ///< 先読みの見比べ（F3。bot の本当の位置を薄い車で重ね、1〜4 で方式を切り替える）

    /**
     * @brief コース・車・演出を、渡されたカメラで描く（ゲームの画面と、bot の視点のウィンドウで使う）
     * @param botView bot の視点で描く時の、そのウィンドウ（映している bot を本当の位置に描く）。ゲームの画面では nullptr
     */
    void DrawWorld(ID3D11DeviceContext* context, const DirectX::XMMATRIX& view, const DirectX::XMMATRIX& proj,
        const BotViewWindow* botView);

    /// @brief F6・F7・F8（音の同期の確認・bot の視点のウィンドウ・見る bot）
    void HandleBotKeys();

    /// @brief 左上の順位表とリザルトの名前を UI に渡す（集めて並べるのは RaceStandings）
    void UpdateStandingsUI();

    /// @brief bot の視点のウィンドウの UI に、その bot の速さ・周回・順位・順位表・アイテム・他車の札を入れる
    void UpdateBotViewUI(BotViewWindow& botView, float dt);

    /// @brief F7：まだ映していない bot のウィンドウを開く（全員を映している・上限の時は、全部閉じる）
    void ToggleBotViews();

    /// @brief 速さ（1フレームあたり）を、スピードメーターの km/h にする（自車と bot で同じ式を使う）
    static float ToMeterKmH(float speedPerFrame);

    static constexpr float NAME_TAG_HEIGHT = 110.0f; ///< 他車の札を出す高さ（車の位置から上へ。車の屋根の少し上）

    /**
     * @brief 他車の上に出す札を作る（画面に映っている車だけ）
     * @param camera 映しているカメラ
     * @param viewerBotId bot の視点の時の、その bot の ID（その bot の札は出さず、自車の札を YOU で出す）。自分の画面では nullopt
     */
    std::vector<CarNameTag> BuildNameTags(const Camera& camera, std::optional<uint8_t> viewerBotId) const;

    // ---- アイテムとオイル ----
    // メンバーは宣言の逆順に消える。この並びで「受け手（上の m_replayRecorder）は入れ物より後に消え、
    // 知らせる側（m_items）は入れ物より先に消える」ので、どちらも消えた相手を触らない。並びを入れ替えないこと
    ItemEventQueue m_itemEvents; ///< アイテムの知らせ（触れた・取った）。Update の決まった位置で1回配る
    RaceItemController m_items;  ///< 箱・持ち物・ダッシュ・オイル（呼ぶ順番だけこのシーンが決める）
    std::vector<OtherCarSample> m_otherCarSamples; ///< 描いた他車の位置（箱を通ったかを調べるため。毎フレーム使い回す）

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
     * @param dt フレームの経過時間
     * @param frameNowMs このフレームの現在時刻
     */
    void UpdateVisuals(float dt, uint32_t frameNowMs);

    /**
     * @brief カメラの追従とUIの数値を更新する
     * @param dt フレームの経過時間
     */
    void UpdateCameraAndUI(float dt);

    /**
     * @brief ドリフト中の車から、タイヤスモークとタイヤ痕を出す（描く姿勢が決まった後）
     * @details 出し方は CarEffects が決める。このシーンは他車を姿勢と速さの形にして渡すだけ
     * @param dt フレームの経過時間
     */
    void UpdateCarEffects(float dt);

    /**
     * @brief 他車の走行音を、自車から見た距離と左右に合わせる（描く姿勢が決まった後）
     * @param dt フレームの経過時間
     */
    void UpdateRemoteCarSounds(float dt);
};