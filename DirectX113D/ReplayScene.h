/**
 * @file ReplayScene.h
 * @brief レースのリプレイ（記録した通信を、ゲーム本編と同じ受信の処理でもう一度流す）
 * @details
 * 自車は記録した物理の結果をなぞる（ReplayCarDrive）。これが「本当の自車」。
 * 他車は記録したパケットを ReplayReceiver が「届いた」ことにして、本編と同じ RemoteCarManager で予想して描く。
 * 自分が送ったパケットも、相手に届くまでの時間だけ遅らせて同じ処理に流し、「相手の画面に映っていた自車」を薄く重ねる。
 * 本当の自車との差が、回線のせいで相手に見えていたずれそのもの。
 * 再生の時刻は自分で持つ（一時停止・スロー・巻き戻しができる）。他車の処理は時刻を外から受け取るので、そのまま使える。
 * 画面の並びはタイトル・レースと同じ（右に Inspector、ゲーム画面の下にパネル）。
 */
#pragma once
#include "Scene.h"
#include "GameObject.h"
#include "StageManager.h"
#include "CameraComponent.h"
#include "RemoteCarManager.h"
#include "ReplayData.h"
#include "ReplayReceiver.h"
#include "ReplayCarDrive.h"
#include "InspectionCamera.h"
#include "EditorPanels.h"
#include "SnapshotInterpolator.h"
#include "ItemBoxField.h"
#include "CarPartsTransforms.h"
#include "TransformData.h"

#include <DirectXMath.h>
#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

class ReplayScene : public Scene
{
public:
    /**
     * @param data 再生する記録（シーンが持つ）
     */
    explicit ReplayScene(ReplayData data);

    void Init(ID3D11Device* device) override;
    void Update() override;
    void Draw(ID3D11DeviceContext* context) override;

    /// @brief 右側の Inspector が使っている幅（ゲーム画面はその左側に収める）
    float GetEditorPanelWidth() const override { return m_editorPanels.GetPanelWidth(); }

private:
    static constexpr int32_t SEEK_STEP_MS = 5000;                  ///< ← → で飛ぶ時間
    static constexpr int32_t END_MARGIN_MS = 2000;                 ///< 記録の最後から、さらに流す時間（最後のパケットの先読みも見せる）
    static constexpr float SPEEDS[] = { 0.25f, 0.5f, 1.0f, 2.0f }; ///< 選べる再生の速さ
    static constexpr int GAP_HISTORY_SIZE = 300;                   ///< ずれのグラフに残すフレーム数（60FPSで5秒）
    static constexpr float SEEN_CAR_ALPHA = 0.45f;                 ///< 「相手の画面での自車」の不透明度（本当の自車と重ねても見分けられるように）
    static constexpr float INTERPOLATED_ALPHA = 0.6f;              ///< 補間で描いた他車の不透明度（届いたままの位置のゴースト 0.3 より濃くして見分ける）
    static constexpr int MAX_INTERPOLATION_BUFFER_MS = 200;        ///< 補間の余裕のスライダーの上限
    static constexpr int32_t ITEM_JUMP_BEFORE_MS = 1000;           ///< 取り合いの場面へ飛ぶ時、どれだけ前から見せるか

    /// @brief アイテムのタブに並べる1行（記録した出来事を、読める文にしたもの）
    struct ItemEventRow
    {
        int32_t timeMs = 0;          ///< GOからの時刻
        std::string text;            ///< 何が起きたか
        bool isDecidedByTime = false; ///< 届いた順とは違う人が取ったか（時刻で決めた効果が出た場面）
    };

    /// @brief 見ている車の、2つの位置のずれ
    struct CarGap
    {
        bool isLocalCar = false; ///< 自車か（自車：本当の位置 → 相手の画面での位置、他車：届いた位置 → 予想した位置）
        uint8_t clientId = 0;
        float forward = 0.0f;    ///< 進む向きのずれ（正なら後の方が前）
        float side = 0.0f;       ///< 横のずれ（正なら後の方が右）
        uint32_t ageMs = 0;      ///< 最後に届いた時点の遅れ
        std::optional<float> interpolatedForward; ///< 他車のみ：補間で描いた位置が、予想した位置より前にどれだけあるか（負なら後ろ）
    };

    ReplayData m_data; ///< 再生する記録

    // ---- 他車（届いたパケット） ----
    ReplayReceiver m_receiver;     ///< 届いたパケットを、届いた時刻に流す受信元
    RemoteCarManager m_remoteCars; ///< 他車（本編と同じ。予想の方式の切り替えと、ずれの計測もそのまま使える）

    // ---- 比べる用：補間で描く他車（同じ届いた状態を、予想せずに過去の時刻で補間する） ----
    std::unordered_map<uint8_t, SnapshotInterpolator> m_interpolators; ///< IDごとの補間
    bool m_showInterpolated = true;  ///< 補間で描いた他車も描くか
    int m_interpolationBufferMs = SnapshotInterpolator::DEFAULT_BUFFER_MS; ///< 補間の余裕

    // ---- 相手の画面での自車（送ったパケット） ----
    std::vector<ReplayPacket> m_sentAsArrivals; ///< 送ったパケットを、送った時刻に「出発した」ものとして並べ直したもの
    ReplayReceiver m_sentReceiver;   ///< 送ったパケットを、相手に届くまでの時間だけ遅らせて流す受信元
    RemoteCarManager m_seenLocalCar; ///< 相手の画面に映っていた自車（相手と同じ受信と予想の処理）
    bool m_showSeenLocalCar = true;  ///< 相手の画面での自車を描くか

    std::vector<RemoteCarState> m_arrivedStates; ///< このフレームに届いた状態（使い回す）

    // ---- アイテム ----
    ItemBoxField m_itemBoxes;                ///< コースの箱（見え方は記録した出来事から決める）
    bool m_showItemBoxes = true;             ///< 箱を描くか
    std::vector<ItemEventRow> m_itemRows;    ///< アイテムのタブに並べる出来事

    ID3D11Device* m_pDevice = nullptr;
    StageManager m_stageManager;
    std::vector<std::unique_ptr<GameObject>> m_gameObjects; ///< 空と自車
    GameObject* m_localCarObject = nullptr; ///< 自車（持ち主は m_gameObjects）
    ReplayCarDrive* m_localDrive = nullptr; ///< 自車を動かす部品（持ち主は自車の GameObject）

    // ---- カメラ ----
    std::unique_ptr<GameObject> m_cameraObject;
    CameraComponent* m_cameraComp = nullptr; ///< カメラ（持ち主はカメラの GameObject）
    GameObject* m_cameraTarget = nullptr;    ///< 今カメラが見ている車
    InspectionCamera m_inspectionCamera;     ///< 横・真上から見るカメラ（ずれを見るため）
    InspectionCamera::Mode m_lastCameraMode = InspectionCamera::Mode::Follow; ///< 前のフレームの置き方
    float m_cameraDistance = 400.0f;         ///< 後ろから追う時の距離（本編と同じ transform.json の値）
    float m_cameraHeight = 120.0f;           ///< 後ろから追う時の高さ
    DirectX::XMMATRIX m_view = DirectX::XMMatrixIdentity();
    DirectX::XMMATRIX m_proj = DirectX::XMMatrixIdentity();

    std::map<std::string, TransformData> m_objectTransforms; ///< 車パーツの基準姿勢
    TransformData m_allOffset;  ///< 車全体の姿勢（大きさだけ使う）
    CarPartsTransforms m_carParts; ///< 車体と各タイヤの、車の中での姿勢

    // ---- 再生 ----
    double m_timeMs = 0.0;      ///< 再生中の時刻（GOからのミリ秒）
    int32_t m_startMs = 0;      ///< 記録の最初
    int32_t m_endMs = 0;        ///< 再生の最後
    bool m_isPaused = false;    ///< 一時停止中か
    int m_speedIndex = 2;       ///< 再生の速さ（SPEEDS の番号。最初は等速）
    int m_cameraIndex = 0;      ///< 0 なら自車、1 からは他車（ID の小さい順）
    bool m_showGhost = true;    ///< 他車の、届いたままの位置も半透明で描くか
    bool m_isCarParamsMismatch = false; ///< 記録した時と、今の車の性能が違うか

    // ---- 画面 ----
    EditorPanels m_editorPanels; ///< 右の Inspector と、ゲーム画面の下のパネル（タイトル・レースと同じ並び）
    std::array<float, GAP_HISTORY_SIZE> m_gapHistory{}; ///< 見ている車の、前後のずれの履歴
    int m_gapHistoryOffset = 0;                         ///< 履歴の書き込み位置

    // ---- 初期化 ----
    void InitStage();  ///< 空とコースを読み込む
    void InitCars();   ///< 自車を作る（他車はパケットが届いた時に作る）
    void InitCamera(); ///< 自車を追うカメラを作る
    void InitNetwork(); ///< 届いたパケットと送ったパケットを、それぞれの受信元に渡す
    void InitItems();   ///< 箱を置き、記録した取り合いの出来事を読める文にする

    /**
     * @brief その時刻の箱の見え方を、記録した出来事から決める
     * @details 毎回最初から当て直すので、巻き戻しても正しい（出来事は1レースで多くて数十）
     * @param nowMs 再生の時刻（GOからのミリ秒）
     */
    void UpdateItemBoxes(int32_t nowMs);

    // ---- 更新 ----
    void HandleInput();                 ///< キーとパッドの操作
    void TogglePause();                 ///< 再生と一時停止を切り替える（最後で止まっていたら最初から）
    void AdvanceTime(float dt);         ///< 再生の時刻を進める
    void ReceiveNetwork(int32_t nowMs); ///< 今の時刻までに届いたパケットを、他車と「相手の画面での自車」に反映する
    void UpdateVisuals();               ///< 自車と他車を、描く時刻の姿勢にする
    void UpdateCamera(float dt);        ///< 見る車を選び、置き方に合わせてカメラを動かす
    void RecordGapHistory();            ///< 再生が進んでいる間、見ている車のずれをグラフに足す

    /**
     * @brief 指定した時刻へ飛ぶ
     * @details 他車の状態は、届いたパケットを順に当てた結果で決まる。戻る時は最初から、進む時は今から、1ステップずつ流し直す
     * @param targetMs 飛ぶ先（GOからのミリ秒）
     */
    void SeekTo(int32_t targetMs);

    // ---- 見ている車 ----
    /// @brief カメラで見ている他車（自車を見ている・まだ届いていない・途絶えている時は nullptr）
    const RemoteCarDrive* FindWatchedRemoteCar() const;

    /// @brief 相手の画面での自車（表示していない・まだ届いていない時は nullptr）
    const RemoteCarDrive* FindSeenLocalCar() const;

    /// @brief その他車を補間で描く姿勢（まだ届いていなければ nullopt）
    std::optional<TransformData> FindInterpolatedPose(uint8_t id) const;

    /// @brief 横・真上のカメラに渡す、見ている車の位置と向き
    InspectionCamera::Subject MakeCameraSubject() const;

    /// @brief 見ている車の、2つの位置のずれ（比べるものが無ければ nullopt）
    std::optional<CarGap> MeasureCarGap() const;

    /**
     * @brief 進んでいる向きを求める（ほぼ止まっている時は車の向き）
     * @param velX 速度X
     * @param velZ 速度Z
     * @param yawDeg 車の向き（止まっている時に使う）
     * @return 向き（度。0 で +Z）
     */
    static float ToCourseDeg(float velX, float velZ, float yawDeg);

    // ---- 画面 ----
    void DrawEditorPanels();     ///< 右の Inspector と下のパネルを描く
    void DrawPlaybackControls(); ///< 再生の操作（Inspector の上に固定）
    void DrawCameraTab();        ///< 見る車・カメラの置き方・表示
    void DrawPredictionTab();    ///< 他車と、相手の画面での自車の予想の方式・ずれの計測
    void DrawNetworkTab();       ///< 他車と、相手の画面での自車に足す悪い回線
    void DrawItemTab();          ///< アイテムの取り合いの出来事と、その場面へ飛ぶボタン
    void DrawGapMonitor();       ///< 下のパネル：見ている車のずれ（数字とグラフ）

    /// @brief 今の再生の時刻（GOからのミリ秒）
    int32_t GetNowMs() const { return static_cast<int32_t>(m_timeMs); }

    /// @brief 今の再生の速さ（一時停止なら 0）
    float GetPlaybackRate() const { return m_isPaused ? 0.0f : SPEEDS[m_speedIndex]; }

    /// @brief ロビーへ戻る
    void ExitReplay();
};