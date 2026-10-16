/**
 * @file ReplayScene.h
 * @brief レースのリプレイ（記録した通信を、ゲーム本編と同じ受信の処理でもう一度流す）
 * @details
 * 自車は記録した物理の結果をなぞる（ReplayCarDrive）。これが「本当の自車」。
 * 他車と「相手の画面に映っていた自車」は、記録したパケットを本編と同じ受信と予想の処理に流し直して描く（ReplayCarStreams）。
 * 本当の自車との差が、回線のせいで相手に見えていたずれそのもの。そのずれを測って出すのは ReplayGapMonitor に任せる。
 * 再生の時刻は自分で持つ（一時停止・スロー・巻き戻しができる）。車の処理は時刻を外から受け取るので、そのまま使える。
 * アイテムの箱と取り合いの出来事の一覧は ReplayItemView に任せる（記録から、その時刻の見え方を決める）。
 * 画面の並びはタイトル・レースと同じ（右に Inspector、ゲーム画面の下にパネル）。
 */
#pragma once
#include "Scene.h"
#include "GameObject.h"
#include "StageManager.h"
#include "CameraComponent.h"
#include "ReplayData.h"
#include "ReplayCarDrive.h"
#include "InspectionCamera.h"
#include "EditorPanels.h"
#include "ReplayCarStreams.h"
#include "ReplayItemView.h"
#include "ReplayGapMonitor.h"
#include "CarPartsTransforms.h"
#include "TransformData.h"

#include <DirectXMath.h>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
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

    ReplayData m_data; ///< 再生する記録（車の受信元はこの中のパケットを指すので、シーンが終わるまで残す）

    ReplayCarStreams m_carStreams; ///< 他車と、相手の画面での自車（記録した通信を流し直して描く）
    ReplayItemView m_items;        ///< アイテムの箱と、取り合いの出来事の一覧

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

    // ---- 画面 ----
    EditorPanels m_editorPanels; ///< 右の Inspector と、ゲーム画面の下のパネル（タイトル・レースと同じ並び）
    ReplayGapMonitor m_gapMonitor; ///< 下のパネル：見ている車のずれ（数字とグラフ）

    // ---- 初期化 ----
    void InitStage();  ///< 空とコースを読み込む
    void InitCars();   ///< 自車を作る（他車はパケットが届いた時に作る）
    void InitCamera(); ///< 自車を追うカメラを作る

    // ---- 更新 ----
    void HandleInput();                 ///< キーとパッドの操作
    void TogglePause();                 ///< 再生と一時停止を切り替える（最後で止まっていたら最初から）
    void AdvanceTime(float dt);         ///< 再生の時刻を進める
    void UpdateVisuals();               ///< 自車と他車を、描く時刻の姿勢にする
    void UpdateCamera(float dt);        ///< 見る車を選び、置き方に合わせてカメラを動かす

    /**
     * @brief 指定した時刻へ飛ぶ
     * @details 他車の状態は、届いたパケットを順に当てた結果で決まる。戻る時は最初から、進む時は今から、1ステップずつ流し直す
     * @param targetMs 飛ぶ先（GOからのミリ秒）
     */
    void SeekTo(int32_t targetMs);

    // ---- 見ている車 ----
    /// @brief カメラで見ている他車（自車を見ている・まだ届いていない・途絶えている時は nullptr）
    const RemoteCarDrive* FindWatchedRemoteCar() const;

    /// @brief 横・真上のカメラに渡す、見ている車の位置と向き
    InspectionCamera::Subject MakeCameraSubject() const;

    /// @brief 見ている車の、2つの位置のずれ（比べるものが無ければ nullopt）
    std::optional<ReplayGapMonitor::CarGap> MeasureCarGap() const;

    // ---- 画面 ----
    void DrawEditorPanels();     ///< 右の Inspector と下のパネルを描く
    void DrawPlaybackControls(); ///< 再生の操作（Inspector の上に固定）
    void DrawCameraTab();        ///< 見る車・カメラの置き方・表示
    void DrawItemTab();          ///< アイテムの取り合いの出来事（「見る」を押されたら、その場面の少し前へ飛ぶ）

    /// @brief 今の再生の時刻（GOからのミリ秒）
    int32_t GetNowMs() const { return static_cast<int32_t>(m_timeMs); }

    /// @brief 今の再生の速さ（一時停止なら 0）
    float GetPlaybackRate() const { return m_isPaused ? 0.0f : SPEEDS[m_speedIndex]; }

    /// @brief ロビーへ戻る
    void ExitReplay();
};