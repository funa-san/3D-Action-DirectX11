#include "Game/Scenes/GameScene.h"
#include "Game/Config/GameConfig.h"
#include "Engine/Core/IClock.h"
#include "Engine/Scene/SceneManager.h"
#include "Engine/Resource/ModelFactory.h"
#include "Engine/Input/IInputDevice.h"
#include "Game/Car/CarController.h"
#include "Game/Car/CarFactory.h"
#include "Game/Car/CarPartsTransforms.h"
#include "Game/Car/ICarInput.h"
#include "Game/Scenes/TitleScene.h"
#include "Game/Scenes/LobbyScene.h"
#include "Engine/Audio/ISoundPlayer.h"
#include "Engine/Graphics/LightingManager.h"
#include "Engine/Graphics/Effect/PostProcess.h"
#include "Engine/Graphics/Effect/ParticleSystem.h"
#include "Engine/Graphics/Effect/GlowRenderer.h"
#include "Engine/Graphics/Effect/TireMarkRenderer.h"
#include "Game/UI/NetworkNoticeUI.h"
#include "Network/Diagnostics/NetworkDiagnostics.h"
#include "Network/Session/IConnectionStatus.h"
#include "Engine/Utility/MathUtility.h"
#include "Game/Scenes/ReplayScene.h"
#include "Game/Bot/LocalBotManager.h"
#include "Game/UI/RaceStandings.h"
#include "Game/Debug/CollisionBoxOverlay.h"
#include "Engine/Graphics/Sprite/SpriteManager.h"

#include <imgui.h>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <algorithm>
#include <cmath>

GameScene::~GameScene()
{
    // シーンを抜けるときに振動を持ち越さない
    InputDevice().StopVibration();

    // 音の同期の確認をしたまま抜けても、bot と BGM を元に戻す（どちらもシーンより長く生きる）
    if (m_remoteCarSounds) m_soundCheck.SetEnabled(false, LocalBots(), *m_remoteCarSounds, SoundPlayer());

    // リプレイを見なかったレースも、記録はファイルに残す（あとで同じ通信を流し直して確かめられるように）
    if (!m_isReplaySaved)
    {
        if (const std::optional<ReplayData> data = m_replayRecorder.BuildData())
        {
            SaveReplay(*data);
        }
    }
}

void GameScene::Init(ID3D11Device* device)
{
    m_pDevice = device;

    // 他車の音（開発用の画面からも切り替えるので、画面を作る InitUI より前に作る）
    m_remoteCarSounds = std::make_unique<RemoteCarSounds>(SoundPlayer());
    m_wasBgmEnabled = SoundPlayer().IsBgmEnabled();

    // 役割ごとに初期化する
    InitStage();
    InitPlayer();
    InitCamera();
    InitUI();

    // 他車の先読みに使う車の性能（全員が同じファイルを読むので、送り手の車と同じ値になる）
    CarPhysicsParams remoteCarParams;
    CarPhysics::LoadParams(CarPhysics::CONFIG_PATH, remoteCarParams);
    m_remoteCars.SetCarParams(remoteCarParams);

    // 送り手側でも同じ値で外挿し、受け手の画面での外れを測る
    RaceNetwork().SetCarParams(remoteCarParams);

    // リプレイの記録を始める（車の性能のハッシュも残し、再生する時に同じ性能かを確かめる）
    m_replayRecorder.Begin(RaceNetwork().GetMyClientId(), CarPhysics::HashParams(remoteCarParams));

    // 車とカメラの生成後に行う
    m_raceFlow.Init(&m_raceManager, m_carController, m_camera.get(), &m_allOffset,
        &RaceNetwork(), &ConnectionStatus(), &SoundPlayer(), &InputDevice(), &Clock(), m_pDevice);

    // スタート前のカメラは、先頭の車から自分の車まで並びに沿って流す（自分が先頭なら、自分の車の前から流す）
    if (RaceNetwork().IsOnlineMode() && RaceNetwork().GetMyGridIndex() > 0)
    {
        DirectX::XMFLOAT3 leadPos{};
        DirectX::XMFLOAT3 leadRot{};
        m_stageManager.GetStartPosition(0, leadPos, leadRot);
        m_raceFlow.SetLeadCarPosition(leadPos);
    }

    // アイテムの箱はコースの中心線をもとに置く。自車を使うので、作った後に行う
    // アイテムは触れた・取ったを知らせるだけで、リプレイの記録は自分で受け取りを登録する（アイテムはリプレイを知らない）
    m_items.Init(m_pDevice, m_stageManager, RaceNetwork(), m_itemEvents, *m_carController, m_allOffset, InputDevice());
    m_replayRecorder.SubscribeItemEvents(m_itemEvents);

#if defined(_DEBUG) || defined(DRIFT_DEV_TOOLS)
    // 開発ビルドでは、配った知らせを画面のログに出す（「誰が受け取るか」が送る側の行から見えない弱点を補う）
    // アイテムの知らせは箱に触れた時だけ出るので、ログがあふれることはない
    m_itemEvents.SetTraceSink([](std::string_view name, size_t handlerCount)
    {
        std::cout << "[ItemEvents] " << name << " -> handlers: " << handlerCount << "\n";
    });
#endif

    ParticleSystem::Instance().Clear();
    TireMarkRenderer::Instance().Clear();

    // ゲームの中の bot にコースを渡す（bot はこれでスタート位置に並び、読み込みの完了を伝える）
    LocalBots().SetCourse(m_stageManager);

    // 重い初期化がすべて終わってから伝える（サーバーは全員分そろうのを待ってGOの時刻を決める）
    RaceNetwork().NotifyLoadComplete();
}

void GameScene::Update(float dt)
{
    InputDevice().Update(dt);

    // このフレームの時刻は1回だけ読む（物理のステップの時刻と、表示の時刻を同じ基準で決める）
    const uint32_t frameNowMs = Clock().NowMs();
    m_frameNowMs = frameNowMs; // 描画でも同じ時刻を使う（Draw・DrawUI で時計を読み直さない）

    // 1フレームの流れ
    // ・受信は物理の前：衝突判定で他車の最新の状態を使う
    // ・判定と送信は物理の後：できたての状態と、それで求めた進行度をそろえて送る
    // ・知らせを配るのは、結果が決まる処理（受信〜送信）が全部終わった後：受け手（記録など）が結果を変えないようにする
    // ・表示は最後：自車も他車も「今 − 1ステップ」の時刻にそろえる
    UpdateRaceFlow(dt);
    UpdateReplay();
    ReceiveNetwork();
    m_items.Update(frameNowMs);
    UpdatePhysics(dt, frameNowMs);
    UpdateRaceJudge(dt);
    SendLocalCar();
    m_itemEvents.Dispatch();
    UpdateVisuals(dt, frameNowMs);
    UpdateCameraAndUI(dt);
    UpdateCarEffects(dt);
    UpdateRemoteCarSounds(dt);
    ParticleSystem::Instance().Update(dt);
}

// --------------------------------------------------------
// 初期化
// --------------------------------------------------------
void GameScene::InitStage()
{
    // 空は部品の組み合わせが変わらないので、GameObject にせずシーンが直接持つ（描く順番は Draw に書く）
    m_skyBox = std::make_unique<SkyBox>();
    m_skyBox->Init(m_pDevice);

    // Jsonファイルを読み込む
    GameConfig::LoadTransformConfig(m_savePath, m_cameraEye, m_cameraTarget, m_cameraDistance, m_cameraHeight, m_allOffset, m_objectTransforms);

    // マップの初期化
    m_stageManager.Init(m_pDevice, "Asset/Config/map.json");
    ModelFactory::Instance().GetType(m_pDevice, "#Plane");
}

void GameScene::InitPlayer()
{
    DirectX::XMFLOAT3 startPos = { 0.0f, 1.0f, 0.0f };
    DirectX::XMFLOAT3 startRot = { 0.0f, 0.0f, 0.0f };

    // ロビー内のスロット順を取得する
    int myPlayerIndex = 0;
    if (RaceNetwork().IsOnlineMode())
    {
        myPlayerIndex = RaceNetwork().GetMyGridIndex();
    }

    std::cout << "[Grid Assign] My Client ID: " << (int)RaceNetwork().GetMyClientId()
        << " -> Assigned Grid Index (Spawn): " << myPlayerIndex << std::endl;

    // グリッド番号に応じたスタート位置と向きを取得する
    m_stageManager.GetStartPosition(myPlayerIndex, startPos, startRot);

    // JSONでロードされた前回の座標を上書きする
    m_allOffset.posX = startPos.x;
    m_allOffset.posY = startPos.y;
    m_allOffset.posZ = startPos.z;
    m_allOffset.rotY = startRot.y;

    // 自車（1台 = 1つの GameObject。動かす部品と見た目の部品を付けたものを CarFactory が作る）
    // 物理は m_allOffset を動かすので、スタート位置に置いてから渡す
    auto playerCar = CarFactory::CreatePlayerCar(
        m_pDevice, &m_allOffset, m_objectTransforms, RaceNetwork().GetMyClientId(), InputDevice(), SoundPlayer());
    m_playerCarObject = playerCar.get();
    m_carController = playerCar->GetComponent<CarController>();
    m_gameObjects.push_back(std::move(playerCar));

    // ゲーム開始時の位置を過去の座標としてセットしておく
    m_carController->SetOldPos(startPos);
    m_carController->SetOldBumperPos(m_carController->GetFrontBumperPos());

    // レースの判定は物理側の姿勢で行う。サーバーの着順を何Pで出すかは、開始時点の並びから求める
    m_raceManager.Init(&m_stageManager, m_carController,
        [network = &RaceNetwork()](uint8_t clientId) { return network->GetRaceSlot(clientId); });
}

void GameScene::InitUI()
{
    m_gameUI = std::make_unique<GameSceneUI>();
    m_gameUI->Init(m_pDevice, SoundPlayer());

    // 開発用の画面を作ってもらう（中身は開発ツールの層にあり、このシーンは知らない。入れないビルドでは空のまま）
    // 通信モニターは通信の中身を見せる開発用の画面なので、具体的なクラスを渡す
    RaceDebugTargets debugTargets;
    debugTargets.device = m_pDevice;
    debugTargets.carController = m_carController;
    debugTargets.camera = m_camera.get();
    debugTargets.allOffset = &m_allOffset;
    debugTargets.objectTransforms = &m_objectTransforms;
    debugTargets.savePath = m_savePath;
    debugTargets.networkDevTools = NetworkDevTools();
    debugTargets.remoteCars = &m_remoteCars;
    debugTargets.remoteCarSounds = m_remoteCarSounds.get();
    debugTargets.gameUI = m_gameUI.get();
    debugTargets.localBots = &LocalBots();
    m_debugOverlay = RaceDebugOverlay::Create(debugTargets);

    SoundPlayer().Stop(SOUND_LABEL::TitleBGM);
}

void GameScene::InitCamera()
{
    m_camera = std::make_unique<Camera>(1280.0f, 720.0f);
    m_camera->GetDistance() = m_cameraDistance;
    m_camera->GetHeight() = m_cameraHeight;

    // 動き方の調整値（無ければ既定値のまま。距離と高さもあれば transform.json より優先する）
    CameraTuningFile::Load(CameraTuningFile::DEFAULT_PATH, m_camera->GetTuning(),
        m_camera->GetDistance(), m_camera->GetHeight());

    // 車同士の弾かれ方と当たり判定の箱の大きさ（無ければ RemoteCarCollision.h の初期値のまま）
    RemoteCarCollision::LoadTuning();

    // カメラは自車の GameObject を追う（見た目の部品が、補間した表示用の姿勢を書き込んでいる）
    if (m_playerCarObject != nullptr)
    {
        m_camera->SetFollowTarget(m_playerCarObject);
    }

    // JSONから読み込んだ値をカメラに反映
    m_camera->GetEye() = m_cameraEye;
    m_camera->GetTarget() = m_cameraTarget;
}

// --------------------------------------------------------
// 更新
// --------------------------------------------------------
void GameScene::UpdateRaceFlow(float dt)
{
    if (!m_carController) return;

    // スタートの演出・GO・ゴールの演出・結果の画面（時刻と入力で進む）
    m_raceFlow.Update(dt);
}

void GameScene::UpdateReplay()
{
    // GO の時刻が決まったら、記録の時刻の基準にする（ソロはサーバーがいないので、ローカル時刻をそのまま使う）
    // RTT も残す（リプレイで、送ったパケットが相手に届くまでの時間の目安にする）
    if (const std::optional<uint32_t> goLocalMs = m_raceFlow.GetGoLocalTime())
    {
        const IRaceNetwork& net = RaceNetwork();
        const uint32_t goServerMs = net.GetGoServerTime().value_or(*goLocalMs);
        const uint32_t rttMs = net.IsOnlineMode() ? net.GetBestRttMs() : 0;
        m_replayRecorder.SetGoTime(*goLocalMs, goServerMs, rttMs);
    }

    // 結果の画面で R / Y が押されたら、リプレイを開く
    if (m_raceFlow.ConsumeReplayRequest())
    {
        OpenReplay();
    }
}

void GameScene::OpenReplay()
{
    std::optional<ReplayData> data = m_replayRecorder.BuildData();
    if (!data) return;

    // 見る前にファイルにも残す（リプレイの画面で記録を持つのはシーンなので、コピーではなく渡す）
    SaveReplay(*data);
    SceneManager::Instance().ChangeScene(std::make_unique<ReplayScene>(std::move(*data)), m_pDevice);
}

void GameScene::SaveReplay(const ReplayData& data)
{
    if (m_isReplaySaved) return;

    const std::string path = ReplayData::MakeNewFilePath();
    m_isReplaySaved = data.SaveToFile(path);
    std::cout << (m_isReplaySaved ? "[Replay] Saved: " : "[Replay] Failed to save: ") << path << std::endl;
}

namespace
{
    /// @brief 結果の画面の上に、リプレイの操作を小さく出す
    void DrawReplayHint()
    {
        const ImGuiIO& io = ImGui::GetIO();
        ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, 16.0f), ImGuiCond_Always, ImVec2(0.5f, 0.0f));
        ImGui::SetNextWindowBgAlpha(0.6f);

        const ImGuiWindowFlags flags =
            ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
            ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
            ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav;

        ImGui::Begin("##ReplayHint", nullptr, flags);
        ImGui::TextUnformatted("[R] / [Y] でリプレイを見る");
        ImGui::End();
    }

    /// @brief 今の音の設定（他車の音の同期あり／なし／本当の音・BGM）と、本当の音からのずれを、画面の右上に出す
    void DrawSoundNotice(const RemoteCarSounds& sounds, bool isBgmEnabled)
    {
        const RemoteCarSounds::SyncMode mode = sounds.GetSyncMode();
        const ImGuiIO& io = ImGui::GetIO();
        ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x - 16.0f, 16.0f), ImGuiCond_Always, ImVec2(1.0f, 0.0f));
        ImGui::SetNextWindowBgAlpha(0.6f);

        const ImGuiWindowFlags flags =
            ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
            ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
            ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav;

        ImGui::Begin("##SoundNotice", nullptr, flags);
        // 同期ありは緑、同期なしは橙、本当の音は水色（録画を見た人にも、どの音か分かるように）
        const ImVec4 color =
            (mode == RemoteCarSounds::SyncMode::Synced) ? ImVec4(0.4f, 1.0f, 0.4f, 1.0f) :
            (mode == RemoteCarSounds::SyncMode::Raw)    ? ImVec4(1.0f, 0.6f, 0.2f, 1.0f) :
                                                          ImVec4(0.5f, 0.85f, 1.0f, 1.0f);
        ImGui::TextColored(color, "他車の音: %s [F4]", RemoteCarSounds::ToName(mode));
        ImGui::Text("BGM: %s [F5]", isBgmEnabled ? "オン" : "オフ");

        // bot がいれば、本当の音からのずれを出す（耳で聞いた違いを、数字でも確かめられるように）
        if (sounds.HasTruth())
        {
            ImGui::Separator();
            sounds.DrawLagStats();
        }
        ImGui::End();
    }

    /// @brief 先読みのずれと一緒に残す条件（この端末に掛けている悪い回線の再現）
    PredictionErrorMeter::Conditions MakeMeasureConditions(const NetworkDiagnostics& diagnostics)
    {
        PredictionErrorMeter::Conditions conditions;
        conditions.simulatedLatencyMs = static_cast<int>(diagnostics.GetSimulatedLatency().count());
        conditions.simulatedDropRate = diagnostics.GetSimulatedDropRate();
        conditions.simulatedJitterMs = diagnostics.GetSimulatedJitterMs();
        return conditions;
    }
}

void GameScene::ReceiveNetwork()
{
    if (!m_carController) return;

    IRaceNetwork& net = RaceNetwork();

    // 接続していなければ他車はいない（切断した時もここで消える）
    if (!net.IsOnlineMode())
    {
        m_remoteCars.Clear();
        return;
    }

    // 通信の層は、届いた状態をゲームの型に直して渡すだけ。車を作る・動かす・描くのはゲーム側
    net.ReceiveGameState();

    // 届いたパケットを、悪い回線の再現を掛ける前のまま記録する（本物の回線で届いたタイミングを残す）
    m_replayRecorder.RecordPackets(net.GetCapturedCarPackets());

    // 部屋から抜けた人の車は消す
    m_remoteCars.RemoveCarsNotIn(net.GetPlayersInRoom());

    // 届いた状態を他車へ反映する（初めて届いた人の車はここで作る。パーツの姿勢は他車モデルの生成に使う）
    const CarPartsTransforms parts = MakeCarPartsTransforms(m_objectTransforms);
    m_remoteCars.ApplyStates(net.GetArrivedCarStates(), MakeMeasureConditions(NetworkDiagnosticsView()),
        m_pDevice, m_allOffset.scale, parts);
}

void GameScene::UpdatePhysics(float dt, uint32_t frameNowMs)
{
    if (!m_carController) return;

    const int stepCount = m_fixedStep.Advance(dt);
    m_frameStepCount = 0;

    // GO の前は、GO の時刻にステップの刻みをそろえ続ける（どの端末も、ちょうど GO から始まるステップで動き出す）
    // カウントダウン中で車は止まっているので、刻みをずらしても見た目は変わらない。処理落ちしても次のフレームでそろい直す
    if (const std::optional<uint32_t> goMs = m_raceFlow.GetGoLocalTime();
        goMs && static_cast<int32_t>(*goMs - frameNowMs) > 0)
    {
        m_fixedStep.AlignTo(frameNowMs, *goMs);
    }

    for (int i = 0; i < stepCount; ++i)
    {
        // 箱に触れたかは「このステップで動いた線分」で調べるので、動く前の位置を残す
        const DirectX::XMFLOAT2 posBeforeStep = { m_allOffset.posX, m_allOffset.posZ };

        // 自車を1ステップ進める（付いている部品の FixedUpdate が呼ばれる。補間の起点も部品が残す）
        const FixedStepInfo step = { FixedStepTimer::STEP_SEC, m_fixedStep.GetStepTimeMs(frameNowMs, i, stepCount) };
        m_playerCarObject->FixedUpdate(step);

        // 衝突も同じ間隔で解決する（フレームレートで押し戻し量が変わらないように。ソロでは他車がいないので何もしない）
        RemoteCarCollision::Resolve(*m_carController, m_allOffset, m_remoteCars.GetCars(), step);

        // 押し戻しまで終わった位置で、箱に触れたか・オイルを踏んだかを調べる
        m_items.OnPhysicsStep(posBeforeStep, step);

        // 押し戻しまで終わった、このステップの結果を記録する（リプレイでは物理を回さず、これをなぞる）
        m_replayRecorder.RecordLocalStep(step.timeMs, m_allOffset,
            m_carController->GetVelocityX(), m_carController->GetVelocityZ(), m_carController->GetCurrentInput());

        // 送るかどうかは、ステップごとの結果で決める（SendLocalCar）。
        // フレームの最後の結果だけで決めると、1フレームで2ステップ以上進んだ時に、途中のステップで変わった操作
        // （スピンの始まりなど）を送らずに飛ばしてしまい、受け手の先読みもサーバーの計算し直しも1ステップずれる
        if (m_frameStepCount < static_cast<int>(m_frameSteps.size()))
        {
            m_frameSteps[m_frameStepCount++] = { m_allOffset, step.timeMs,
                m_carController->GetVelocityX(), m_carController->GetVelocityZ(), m_carController->GetCurrentInput() };
        }
    }
}

void GameScene::UpdateRaceJudge(float dt)
{
    if (!m_carController) return;

    // 他車とサーバーの結果は、通信の窓口からここで集めて渡す（RaceManager は通信を知らない）
    const IRaceNetwork& net = RaceNetwork();
    const bool isOnline = net.IsOnlineMode();

    std::array<const IRaceVehicle*, RaceManager::MAX_OTHER_CARS> otherCars{};
    size_t otherCount = 0;
    for (const auto& [id, car] : m_remoteCars.GetCars())
    {
        if (otherCount >= otherCars.size()) break;
        otherCars[otherCount++] = car.drive;
    }

    const auto& serverResult = net.GetRaceResult();

    RaceJudgeInput input;
    input.dt = dt;
    input.isOnline = isOnline;
    input.otherCars = std::span<const IRaceVehicle* const>(otherCars.data(), otherCount);
    input.serverResult = serverResult ? &*serverResult : nullptr;

    // 周回・ゴール・順位は、このフレームの物理の結果で判定する
    m_raceManager.Update(input);
    m_stageManager.Update(dt);
}

void GameScene::SendLocalCar()
{
    if (!m_carController) return;

    // 自車の状態を1つにまとめてネットワーク層へ渡す（物理の直後なので、できたての状態）
    // 送るかどうか（決まった間隔か、操作が変わったか、受け手の画面で外れたか）はネットワーク層が決める
    // 道の上か・ゴールしたか・進行度は、周回の判定が出したこのフレームの値を使う
    LocalCarSnapshot local;
    local.isOnRoad = m_raceManager.GetIsOnRoad();
    local.isFinished = m_carController->GetRaceData().IsFinished();
    local.raceProgress = m_carController->GetRaceProgress();

    const auto send = [this, &local](const TransformData& pose, uint32_t timeMs, float velX, float velZ, const CarInputState& input)
        {
            local.transform = pose;
            local.stateTimeMs = timeMs;
            local.velX = velX;
            local.velZ = velZ;
            local.input = input;

            // 近くに他車がいる時ほど、受け手の画面での外れを厳しく見る（当たり判定は各自の画面で行うため）
            local.nearestCarDistance = m_remoteCars.GetNearestDistance(pose.posX, pose.posZ);

            RaceNetwork().SendLocalCar(local);

            // 送ったパケットも記録する（リプレイで「相手の画面での自車」を再現するため）
            m_replayRecorder.RecordSentPackets(RaceNetwork().GetSentCarPackets());
        };

    // このフレームで進めたステップを順に見て、ステップごとに送るかを決める（UpdatePhysics の説明）
    for (int i = 0; i < m_frameStepCount; ++i)
    {
        const PhysicsStepResult& step = m_frameSteps[i];
        send(step.pose, step.timeMs, step.velX, step.velZ, step.input);
    }

    // ステップが進まなかったフレームは、今の状態で決める（同じ時刻の状態は CarSendScheduler が2回送らない）
    if (m_frameStepCount == 0)
    {
        send(m_allOffset, m_carController->GetPhysicsTimeMs(),
            m_carController->GetVelocityX(), m_carController->GetVelocityZ(), m_carController->GetCurrentInput());
    }
}

void GameScene::UpdateVisuals(float dt, uint32_t frameNowMs)
{
    // 物理は60Hz、描画はフレームごとなので、2つのステップの間のどこを描くかを自車に伝える
    // 混ぜた結果は、いつも「今 − 1ステップ」の時刻になる（FixedStepTimer::GetRenderTimeMs）
    if (m_carController)
    {
        m_carController->SetRenderAlpha(m_fixedStep.GetAlpha());
    }

    // 他車も自車と同じ時刻で描く（そろえないと、並んで走っていても他車だけ前に見える）
    m_remoteCars.UpdateDisplay(frameNowMs, dt);

    // 描いた他車が箱を通ったら、サーバーの結果を待たずに見た目だけ先に隠す（他車は「今」の位置に描いているので、待つと通り過ぎてから消える）
    m_otherCarSamples.clear();
    for (const auto& [id, car] : m_remoteCars.GetCars())
    {
        const RemoteCarDrive& drive = *car.drive;
        m_otherCarSamples.push_back(OtherCarSample{
            id, { drive.GetPosX(), drive.GetPosZ() }, drive.GetLatestInput().boost,
            !drive.IsFinished() && !drive.IsTimeout() });
    }
    m_items.UpdateOtherCars(m_otherCarSamples, frameNowMs);

    // 見比べ中は、描いた他車と同じ時刻の bot の本当の位置を求めて、ずれを測る
    m_compareDemo.Update(m_remoteCars, LocalBots(), frameNowMs);

    // bot の視点も、描いた他車と同じ時刻にそろえる
    // 操作のランプは、音の同期の確認で音を出している bot のウィンドウにだけ出す
    const LocalBot* soundTarget = m_soundCheck.IsEnabled() ? LocalBots().GetTarget() : nullptr;
    for (const std::unique_ptr<BotViewWindow>& botView : m_botViews)
    {
        const LocalBot* bot = LocalBots().FindByNumber(botView->GetBotNumber());
        botView->Update(bot, m_remoteCars.GetDisplayMs(), dt, bot && bot == soundTarget);
    }

    for (auto& obj : m_gameObjects)
    {
        obj->Update(dt);
    }
}

void GameScene::UpdateCameraAndUI(float dt)
{
    if (m_carController && m_gameUI)
    {
        // スピードメーター
        float vx = m_carController->GetVelocityX();
        float vz = m_carController->GetVelocityZ();
        // 小数のまま渡す（整数にすると、針が 1km/h ごとにカクカク動く）
        m_gameUI->UpdateSpeed(ToMeterKmH(std::hypot(vx, vz)));

        // ラップカウンター（最初の周が0の場合は1周目として表示する）
        auto& raceData = m_carController->GetRaceData();
        int currentLap = raceData.GetCurrentLap();
        if (currentLap == 0) currentLap = 1;
        m_gameUI->UpdateLap(currentLap);

        // 順位
        m_gameUI->UpdateRank(raceData.GetCurrentRank());

        // 左上の順位表（2人以上の時だけ出る）
        UpdateStandingsUI();

        // UIのテスト再生用タイマー
        m_gameUI->Update(dt);

        // ランキングUIのアニメーションタイマー
        bool isRanking = (m_raceManager.GetState() == RaceState::Ranking);
        m_gameUI->UpdateRankingTimer(dt, isRanking);
    }

    // カメラは Init で必ず作るが、確認は1か所にまとめる（使う所ごとに確認したり、しなかったりしない）
    if (m_camera)
    {
        // ダッシュ中はカメラの距離・高さ・画角を変える（量は camera.json）
        if (m_carController)
        {
            m_camera->SetBoosting(m_carController->IsBoosting());

            // スピン中は車の向きを追わない（終わったら真後ろへ戻る）
            m_camera->SetSpinning(m_carController->IsSpinning());
        }

        m_camera->Update(dt);
        m_view = m_camera->GetView();
        m_proj = m_camera->GetProj();
        LightingManager::Instance().SetCameraPos(m_camera->GetEye());
    }

    // 速度に応じた演出量をポストプロセスへ渡す
    if (auto* pp = PostProcessAccess::Get(); pp && m_carController)
    {
        // 車の最高速（car_physics.json の max_speed）を 1 として渡す。バック中は速度演出を出さない
        const float maxSpeed = m_carController->GetMaxSpeed();
        const float speed = m_carController->GetForwardDriveSpeed();
        pp->SetSpeed(maxSpeed > 0.0f ? speed / maxSpeed : 0.0f);

        // ダッシュの効きはカメラと同じ値を使う（始まりと終わりのなめらかさを camera.json でそろえる）
        if (m_camera) pp->SetBoost(m_camera->GetBoostBlend());
    }

    // F2 で見せるモードを切り替える（開発用の窓・右のパネル・下の通信モニターを全部隠す）
    if (InputDevice().GetKeyTrigger(VK_F2))
    {
        m_isShowMode = !m_isShowMode;
    }

    // F3 で先読みの見比べ（見比べ中は 1〜4 で方式を切り替える）。見せるモードと一緒に使う想定
    m_compareDemo.HandleInput(InputDevice(), m_remoteCars);

    // F4 で他車の音を 同期あり → 同期なし → 本当の音 → 同期あり と切り替える（見せるモードのまま録画で聞き比べられるように、キーでも切り替える）
    // 本当の音は bot がいる時だけ（人の相手は本当の操作が分からない）
    if (m_remoteCarSounds && InputDevice().GetKeyTrigger(VK_F4))
    {
        using SyncMode = RemoteCarSounds::SyncMode;
        SyncMode next = SyncMode::Synced;
        switch (m_remoteCarSounds->GetSyncMode())
        {
        case SyncMode::Synced: next = SyncMode::Raw; break;
        case SyncMode::Raw:    next = m_remoteCarSounds->HasTruth() ? SyncMode::Truth : SyncMode::Synced; break;
        case SyncMode::Truth:  next = SyncMode::Synced; break;
        }
        m_remoteCarSounds->SetSyncMode(next);
        m_soundNoticeSec = SOUND_NOTICE_SEC;
    }

    HandleBotKeys();

    // 他車の上の札（カメラを動かした後に、同じ行列で位置を求める）
    if (m_gameUI && m_camera) m_gameUI->UpdateNameTags(BuildNameTags(*m_camera, std::nullopt));
    for (const std::unique_ptr<BotViewWindow>& botView : m_botViews) UpdateBotViewUI(*botView, dt);

    // BGM は F5（Application がどの画面でも切り替える）。変わったら、ここでも設定を画面に出す
    const bool isBgmEnabled = SoundPlayer().IsBgmEnabled();
    if (isBgmEnabled != m_wasBgmEnabled) m_soundNoticeSec = SOUND_NOTICE_SEC;
    m_wasBgmEnabled = isBgmEnabled;
    m_soundNoticeSec = (std::max)(0.0f, m_soundNoticeSec - dt);

    // 開発用の窓は、DrawUI ではなくここ（Update の中）で出す。
    // Application は Update の直後に右のパネルの幅を聞いて画面の割り付けを決めるので、それより前に窓を出しておく必要がある
    // （DrawUI で出すと、幅が1フレーム遅れて伝わり、シーンを切り替えた瞬間にゲーム画面が一瞬広がる）
    if (m_debugOverlay && !m_isShowMode)
    {
        m_debugOverlay->Draw();
    }
}

void GameScene::HandleBotKeys()
{
    // F6 で音の同期の確認（bot がその場で音を出す。もう一度押すと、bot は走り出す）
    if (m_remoteCarSounds && InputDevice().GetKeyTrigger(VK_F6))
    {
        m_soundCheck.SetEnabled(!m_soundCheck.IsEnabled(), LocalBots(), *m_remoteCarSounds, SoundPlayer());
    }

    // F7 で bot の視点のウィンドウを1つずつ開く（全員を開いた後は、全部閉じる。ウィンドウの閉じるボタンでも1つずつ閉じる）
    if (InputDevice().GetKeyTrigger(VK_F7)) ToggleBotViews();
    std::erase_if(m_botViews, [](const std::unique_ptr<BotViewWindow>& botView) { return botView->IsCloseRequested(); });

    // F8 で、音の同期の確認で音を出す bot を変える
    if (InputDevice().GetKeyTrigger(VK_F8)) LocalBots().SelectNextTarget();
}

void GameScene::UpdateStandingsUI()
{
    if (!m_gameUI || !m_carController) return;

    // 自分と他車を順位の順に並べる（ゴールした車はゴールした順）（オンラインでなければ自分だけなので、順位表は出ない）
    const StandingsView standings = RaceStandings::Collect(RaceNetwork(), m_remoteCars, *m_carController);
    m_gameUI->UpdateStandings(standings.rows, standings.count, standings.localSlot);

    // リザルトに出す名前（自分は YOU、bot は BOT 1 など）
    m_gameUI->UpdatePlayerNames(RaceStandings::CollectPlayerNames(RaceNetwork(), LocalBots()));
}

float GameScene::ToMeterKmH(float speedPerFrame)
{
    const float kmh = MAX_SPEED_KMH * (1.0f - std::exp(-speedPerFrame * ACCELERATION_CURVE));
    return std::clamp(kmh, 0.0f, MAX_SPEED_KMH);
}

void GameScene::ToggleBotViews()
{
    // まだ映していない bot を、足した順に探す
    const LocalBotManager& bots = LocalBots();
    const LocalBot* next = nullptr;
    for (int i = 0; i < bots.GetBotCount() && !next; ++i)
    {
        const LocalBot* bot = bots.GetBotAt(i);
        const bool isShown = std::any_of(m_botViews.begin(), m_botViews.end(),
            [bot](const std::unique_ptr<BotViewWindow>& botView) { return botView->GetBotNumber() == bot->GetNumber(); });
        if (!isShown) next = bot;
    }

    if (!next || m_botViews.size() >= MAX_BOT_VIEWS || !m_camera)
    {
        m_botViews.clear();
        return;
    }

    // キーが届いたので、今このスレッドで手前にあるのはゲームのウィンドウ。開いた順に、重ならないように並べる
    auto botView = std::make_unique<BotViewWindow>(*m_camera, next->GetNumber());
    if (botView->Open(m_pDevice, GetActiveWindow(), SoundPlayer(), static_cast<int>(m_botViews.size())))
    {
        m_botViews.push_back(std::move(botView));
    }
}

void GameScene::UpdateBotViewUI(BotViewWindow& botView, float dt)
{
    const LocalBot* bot = LocalBots().FindByNumber(botView.GetBotNumber());
    GameSceneUI& ui = botView.GetUI();
    const BotHudInfo& hud = botView.GetHudInfo();

    // スピードメーターと周回（自車と同じ式。最初の周は 1、ゴールした後は最後の周のまま）
    ui.UpdateSpeed(ToMeterKmH(hud.speed));
    ui.UpdateLap(std::clamp(static_cast<int>(std::floor(hud.raceProgress)) + 1, 1, RACE_LAP_COUNT));

    // 順位表と順位は、自分の画面の並びを bot を自分として見た形にする（並べる値は自分の画面で描いている他車のもの）
    if (bot && m_carController)
    {
        const int botSlot = RaceNetwork().GetRaceSlot(bot->GetClientId());
        const StandingsView seen = RaceStandings::SeenBy(
            RaceStandings::Collect(RaceNetwork(), m_remoteCars, *m_carController), botSlot, bot->GetNumber());
        ui.UpdateStandings(seen.rows, seen.count, seen.localSlot);
        if (const int rank = RaceStandings::RankOf(seen, botSlot); rank > 0) ui.UpdateRank(rank);
    }

    // 左下のアイテム（bot は取ったらすぐ持つので、取得中のゲージは無い）
    ItemHudState item;
    item.isVisible = hud.isRacing && m_items.IsEnabled();
    item.item.state = hud.heldItem ? ItemSlotState::Holding : ItemSlotState::Empty;
    if (hud.heldItem) item.item.kind = *hud.heldItem;
    item.item.isBoosting = hud.isBoosting;
    ui.UpdateItemHud(item);

    // 他車の札（bot の画面では、自車に YOU の札を出す）
    ui.UpdateNameTags(BuildNameTags(botView.GetCamera(), botView.GetBotClientId()));

    ui.Update(dt);
}

std::vector<CarNameTag> GameScene::BuildNameTags(const Camera& camera, std::optional<uint8_t> viewerBotId) const
{
    std::vector<CarNameTag> tags;
    const IRaceNetwork& net = RaceNetwork();
    if (!net.IsOnlineMode()) return tags;

    const std::array<PlayerName, MAX_RACE_PLAYERS> names = RaceStandings::CollectPlayerNames(net, LocalBots());
    const DirectX::XMMATRIX viewProj = camera.GetView() * camera.GetProj();
    const DirectX::XMFLOAT3& eye = camera.GetEye();

    const auto add = [&](const TransformData& pose, int slot, bool isYou)
    {
        if (slot < 0 || slot >= MAX_RACE_PLAYERS) return;

        const float topY = pose.posY + NAME_TAG_HEIGHT;
        const std::optional<DirectX::XMFLOAT2> pos = NameTagHud::ProjectToHud({ pose.posX, topY, pose.posZ }, viewProj);
        if (!pos) return;

        CarNameTag tag;
        tag.x = pos->x;
        tag.y = pos->y;
        tag.scale = NameTagHud::ScaleForDistance(std::hypot(pose.posX - eye.x, topY - eye.y, pose.posZ - eye.z));
        tag.slot = slot;
        tag.isYou = isYou;
        tag.botNumber = (!isYou && names[slot].isBot) ? names[slot].botNumber : 0;
        tags.push_back(tag);
    };

    // 他車は、描いている姿勢の上に出す（bot の視点では、映している bot 自身には出さない）
    for (const auto& [id, car] : m_remoteCars.GetCars())
    {
        if (!car.drive || (viewerBotId && *viewerBotId == id)) continue;
        add(car.drive->GetMotionState().pose, net.GetRaceSlot(id), false);
    }

    // bot の視点では、この PC で遊んでいる人の車にも出す
    if (viewerBotId && m_carController)
    {
        add(m_carController->GetRenderPose(), net.GetMyGridIndex(), true);
    }
    return tags;
}

void GameScene::UpdateCarEffects(float dt)
{
    // 他車は、描いている姿勢と速さだけを渡す（演出の側は他車の部品を知らない）
    m_otherCarEffects.clear();
    for (const auto& [id, car] : m_remoteCars.GetCars())
    {
        if (!car.drive) continue;
        m_otherCarEffects.push_back({ id, car.drive->GetMotionState(), !car.drive->IsTimeout() });
    }

    m_carEffects.Update(dt, m_carController, m_otherCarEffects,
        MakeCarPartsTransforms(m_objectTransforms), m_stageManager);
}

void GameScene::UpdateRemoteCarSounds(float dt)
{
    if (!m_remoteCarSounds || !m_carController) return;

    // 聞くのは自車（カメラは自車のすぐ後ろなので、自車の位置と向きで聞こえ方を決める）
    const TransformData pose = m_carController->GetRenderPose();

    // bot は同じ PC で動いているので、通信を通らない本当の操作が分かる（本当の音を鳴らし、ずれを測るのに使う）。
    // 画面の他車と同じ時刻の操作を聞く（時刻がずれると、その分までずれに入ってしまう）
    const uint32_t displayMs = m_remoteCars.GetDisplayMs();
    const LocalBotManager& bots = LocalBots();
    const RemoteCarSounds::TruthSource truth = [&bots, displayMs](uint8_t carId) -> std::optional<RemoteCarSounds::TrueDrive>
    {
        const LocalBot* bot = bots.FindByClientId(carId);
        if (!bot) return std::nullopt;

        const std::optional<BotTrueDrive> drive = bot->GetTrueDriveAt(displayMs);
        if (!drive) return std::nullopt;
        return RemoteCarSounds::TrueDrive{ drive->input, drive->forwardSpeed, drive->posX, drive->posZ, drive->isRacing };
    };

    m_soundCheck.SelectCar(bots, *m_remoteCarSounds);
    m_remoteCarSounds->Update(m_remoteCars.GetCars(), { pose.posX, pose.posZ, pose.rotY }, dt, m_frameNowMs, displayMs, truth);
    m_soundCheck.Record(*m_remoteCarSounds, m_frameNowMs);
}

// --------------------------------------------------------
// 描画
// --------------------------------------------------------
void GameScene::Draw(ID3D11DeviceContext* context)
{
    DrawWorld(context, m_view, m_proj, nullptr);

    // 開発用：車同士の当たり判定の箱（オンの時だけ。ImGui の背景に描く）
    CollisionBoxOverlay::Draw(m_view, m_proj, SpriteManager::Instance().GetScreenLayout(), m_frameNowMs);
}

void GameScene::DrawSubWindows(ID3D11DeviceContext* context)
{
    for (const std::unique_ptr<BotViewWindow>& botView : m_botViews)
    {
        const BotViewWindow& window = *botView;
        botView->Render(context,
            [&](const DirectX::XMMATRIX& view, const DirectX::XMMATRIX& proj)
            {
                DrawWorld(context, view, proj, &window);
            },
            [&](GameSceneUI& ui)
            {
                // 自分の画面と同じ UI（スピード・周回・順位・アイテム・札と、カウントダウン）。値は UpdateBotViewUI で入れてある
                const RaceState state = m_raceManager.GetState();
                ui.Draw(static_cast<int>(state), !window.GetHudInfo().isFinished);
                ui.DrawCountdown(static_cast<int>(state), m_raceManager.GetCountdownTimer());
            });
    }
}

void GameScene::DrawWorld(ID3D11DeviceContext* context, const DirectX::XMMATRIX& view, const DirectX::XMMATRIX& proj,
    const BotViewWindow* botView)
{
    // 地面を先に描く
    m_stageManager.Draw(context, view, proj);

    // タイヤ痕（地面の上、車の下に見えるよう、この間に描く）
    TireMarkRenderer::Instance().Draw(context, view, proj);

    // 空
    m_skyBox->Draw(context, view, proj);

    // 自車
    for (auto& obj : m_gameObjects)
    {
        obj->Draw(context, view, proj);
    }

    if (botView)
    {
        // bot の視点：その bot だけは、先読みした位置ではなく本当の位置に描く（bot の画面での自車なので）
        const std::optional<uint8_t> botId = botView->GetBotClientId();
        m_remoteCars.Draw(context, view, proj, false, 1.0f, botId);

        const auto it = botId ? m_remoteCars.GetCars().find(*botId) : m_remoteCars.GetCars().end();
        const std::optional<BotTruePose>& truth = botView->GetPose();
        if (it != m_remoteCars.GetCars().end() && truth)
        {
            const TransformData pose = it->second.drive->MakePoseAt(truth->posX, truth->posY, truth->posZ, truth->yawDeg);
            it->second.model->DrawPose(context, view, proj, pose, 1.0f);

            // DrawPose はランプを光らせないので、本当の操作で光らせる（届いた操作だと、遅れの分だけ光るのが遅れる）
            std::vector<GlowQuad> glows;
            botView->EmitBrakeLamp(pose, it->second.model->GetBodyOffsetY(), glows);
            for (const GlowQuad& glow : glows) GlowRenderer::Instance().Add(glow);
        }
    }
    else
    {

        // 他車（半透明のゴーストは空の後に描くので、空の上に正しく重なる）
        // 見比べ中は、届いたままの位置のゴーストは出さない（薄い車が2種類あると、どれが本当の位置か分からない）
        m_remoteCars.Draw(context, view, proj,
            NetworkDiagnosticsView().IsGhostVisible() && !m_compareDemo.IsEnabled());

        // 見比べ中は、bot の本当の位置に薄い車を重ねる
        m_compareDemo.Draw(context, view, proj, m_remoteCars);
    }

    // ランプの光（車を全部描いた後に足す）
    GlowRenderer::Instance().Draw(context, view, proj);

    // アイテムの箱と置かれたオイル（少し透けるので、不透明な物体の後に描く）
    m_items.Draw(context, view, proj, m_frameNowMs);

    // パーティクルは半透明なので、不透明な物体をすべて描いた後に重ねる
    ParticleSystem::Instance().Draw(context, view, proj);
}

void GameScene::DrawUI(ID3D11DeviceContext* context)
{
    // UIを使う処理は、すべて null の確認の内側に置く
    if (m_gameUI)
    {
        const RaceState state = m_raceManager.GetState();

        // 走っている間は、持ち物と、スピン・取った人のお知らせを出す
        // 誰かがゴールすると Finished になるが、自分がまだゴールしていなければ走り続けているので出したままにする
        const bool isLocalFinished = m_carController && m_carController->GetRaceData().IsFinished();
        const bool isRacing = (state == RaceState::Go || state == RaceState::Racing)
            || (state == RaceState::Finished && !isLocalFinished);
        m_gameUI->UpdateItemHud(m_items.GetHudState(isRacing, m_frameNowMs));

        // 見比べ中は、先読みの方式と本当の位置とのずれを上に出す
        m_gameUI->UpdateCompare(m_compareDemo.GetView(m_remoteCars.GetPredictionMode()));

        // スピード・ラップ・順位・アイテム
        m_gameUI->Draw(static_cast<int>(state), isRacing);

        // カウントダウン
        m_gameUI->DrawCountdown(static_cast<int>(state), m_raceManager.GetCountdownTimer());

        // ゴール演出
        const float goalTimer = m_raceFlow.GetGoalAnimTimer();
        if (goalTimer > 0.0f)
        {
            m_gameUI->DrawGoal(goalTimer);
        }

        if (state == RaceState::Ranking)
        {
            m_gameUI->DrawRanking(m_raceManager.GetFinalRanking(), m_raceManager.GetFinalTimes());
        }
        else if (state == RaceState::ResultSelect)
        {
            m_gameUI->DrawResultSelect(m_raceFlow.GetResultCursorIndex());
        }

        // スタートの演出は黒い画面から始める（ほかの UI の上から覆う）
        m_gameUI->DrawFade(m_raceFlow.GetStartFadeAlpha());
    }

    // 結果の画面では、リプレイを見られることを知らせる
    if (m_raceFlow.CanRequestReplay())
    {
        DrawReplayHint();
    }

    // 音の同期の確認（閉じるボタンでもやめられる）。同じ数字を出すので、右上のお知らせの代わりになる
    if (m_remoteCarSounds && m_soundCheck.IsEnabled())
    {
        if (!m_soundCheck.Draw(LocalBots(), *m_remoteCarSounds))
        {
            m_soundCheck.SetEnabled(false, LocalBots(), *m_remoteCarSounds, SoundPlayer());
        }
    }
    // 音を切り替えた直後と、同期あり以外の間と、先読みの見比べ（F3）の間は、今の音の設定とずれを出す
    // （録画を見た人にどの音か分かるように。聞き比べている間は、数字も見続けられるように）
    else if (m_remoteCarSounds &&
        (m_soundNoticeSec > 0.0f || m_remoteCarSounds->GetSyncMode() != RemoteCarSounds::SyncMode::Synced || m_compareDemo.IsEnabled()))
    {
        DrawSoundNotice(*m_remoteCarSounds, SoundPlayer().IsBgmEnabled());
    }

    // 自分の回線が切れた場合の通知
    if (m_raceFlow.IsConnectionLost())
    {
        const IConnectionStatus& connection = ConnectionStatus();
        NetworkNoticeUI::Draw(
            NetworkNoticeUI::ToMessageText(connection.GetConnectionState(), connection.GetRejectReason()),
            "[Enter] / [A] でタイトルへ戻ります");
    }
}