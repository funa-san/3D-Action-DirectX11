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
    UpdateTireSmoke(dt);
    UpdateTireMarks(dt);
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
    LocalCarSnapshot local;
    local.transform = m_allOffset;
    local.stateTimeMs = m_carController->GetPhysicsTimeMs();
    local.velX = m_carController->GetVelocityX();
    local.velZ = m_carController->GetVelocityZ();
    local.input = m_carController->GetCurrentInput();
    local.isOnRoad = m_raceManager.GetIsOnRoad();
    local.isFinished = m_carController->GetRaceData().IsFinished();
    local.raceProgress = m_carController->GetRaceProgress();

    // 近くに他車がいる時ほど、受け手の画面での外れを厳しく見る（当たり判定は各自の画面で行うため）
    local.nearestCarDistance = m_remoteCars.GetNearestDistance(m_allOffset.posX, m_allOffset.posZ);

    RaceNetwork().SendLocalCar(local);

    // 送ったパケットも記録する（リプレイで「相手の画面での自車」を再現するため）
    m_replayRecorder.RecordSentPackets(RaceNetwork().GetSentCarPackets());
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

    // 見比べ中は、描いた他車と同じ時刻の bot の本当の位置を求めて、ずれを測る
    m_compareDemo.Update(m_remoteCars, LocalBots(), frameNowMs);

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
        float speedMagnitude = std::hypot(vx, vz);
        float calculatedSpeed = MAX_SPEED_KMH * (1.0f - std::exp(-speedMagnitude * ACCELERATION_CURVE));
        // 小数のまま渡す（整数にすると、針が 1km/h ごとにカクカク動く）
        m_gameUI->UpdateSpeed(std::clamp(calculatedSpeed, 0.0f, MAX_SPEED_KMH));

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

    // ダッシュ中はカメラの距離・高さ・画角を変える（量は camera.json）
    if (m_camera && m_carController)
    {
        m_camera->SetBoosting(m_carController->IsBoosting());
    }

    m_camera->Update(dt);
    m_view = m_camera->GetView();
    m_proj = m_camera->GetProj();

    if (m_camera)
    {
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

    if (m_debugOverlay && !m_isShowMode)
    {
        m_debugOverlay->Draw();
    }
}

void GameScene::UpdateStandingsUI()
{
    if (!m_gameUI || !m_carController) return;

    // 1行ずつ、何Pか・進行度・ID・回線の様子を集める。オンラインでなければ自分だけ（順位表は出ない）
    struct Entry { StandingRow row; float progress; uint8_t id; };
    std::vector<Entry> entries;

    IRaceNetwork& net = RaceNetwork();
    const bool isOnline = net.IsOnlineMode();
    const uint8_t myId = net.GetMyClientId();
    const int mySlot = isOnline ? net.GetMyGridIndex() : 0;

    StandingRow me;
    me.slot = mySlot;
    me.isMe = true;
    entries.push_back({ me, m_carController->GetRaceProgress(), myId });

    if (isOnline)
    {
        for (const auto& [id, car] : m_remoteCars.GetCars())
        {
            const int slot = net.GetRaceSlot(id);
            if (slot < 0 || !car.drive) continue;

            // 相手の回線の様子は、届いたパケットから受け手が測った値（遅れとロス）
            StandingRow other;
            other.slot = slot;
            other.link = net.GetPeerLinkStats(id);
            other.isTimeout = car.drive->IsTimeout();
            entries.push_back({ other, car.drive->GetRaceProgress(), id });
        }
    }

    // 進んでいる順。同じなら ID の小さい方を前（RaceManager::CalculateRank と同じ）
    std::sort(entries.begin(), entries.end(), [](const Entry& a, const Entry& b)
        {
            if (a.progress != b.progress) return a.progress > b.progress;
            return a.id < b.id;
        });

    std::array<StandingRow, 4> rows{};
    const int count = static_cast<int>((std::min)(entries.size(), rows.size()));
    for (int i = 0; i < count; ++i) rows[i] = entries[i].row;

    m_gameUI->UpdateStandings(rows, count, mySlot);

    // リザルトに出す名前（自分は YOU、bot は BOT 1 など）。部屋にいる人から、bot かどうかを調べる
    std::array<PlayerName, 4> names{};
    if (isOnline)
    {
        for (uint8_t id : net.GetPlayersInRoom())
        {
            const int slot = net.GetRaceSlot(id);
            if (slot < 0 || slot >= 4) continue;
            if (const LocalBot* bot = LocalBots().FindByClientId(id))
            {
                names[slot].isBot = true;
                names[slot].botNumber = bot->GetNumber();
            }
        }
    }
    m_gameUI->UpdatePlayerNames(names);
}

DirectX::XMFLOAT3 GameScene::GetPartWorldPos(const TransformData& localTransform, const TransformData& carPose) const
{
    // 見た目の部品（CarModelComponent）と同じ合成順・同じ表示用の姿勢にして、見えているタイヤ位置と一致させる
    const DirectX::XMMATRIX mLocal =
        DirectX::XMMatrixTranslation(localTransform.posX, localTransform.posY, localTransform.posZ);

    const DirectX::XMMATRIX mAll =
        DirectX::XMMatrixScaling(carPose.scale, carPose.scale, carPose.scale) *
        DirectX::XMMatrixRotationRollPitchYaw(
            DirectX::XMConvertToRadians(carPose.rotX),
            DirectX::XMConvertToRadians(carPose.rotY),
            DirectX::XMConvertToRadians(carPose.rotZ)) *
        DirectX::XMMatrixTranslation(carPose.posX, carPose.posY, carPose.posZ);

    DirectX::XMFLOAT3 result;
    DirectX::XMStoreFloat3(&result, (mLocal * mAll).r[3]);
    return result;
}

void GameScene::UpdateTireSmoke(float dt)
{
    if (!m_carController || !m_carController->IsDrifting()) return;

    // 滑りの強さを 0.0〜1.0 に正規化する（閾値ちょうどでは薄く、大きく滑るほど濃く）
    const float lateral = std::abs(m_carController->GetLateralSpeed());
    const float intensity = std::clamp((lateral - CarPhysics::SLIDE_THRESHOLD) / 15.0f, 0.15f, 1.0f);

    const DirectX::XMFLOAT3 velocity = {
        m_carController->GetVelocityX() * 60.0f, // 1/60秒あたりの速度を秒速へ変換
        0.0f,
        m_carController->GetVelocityZ() * 60.0f
    };

    const ParticleSystem::SmokeSettings& smoke = ParticleSystem::Instance().GetSmokeSettings();

    // 1秒あたりの発生数を滑りの強さで変える（最大の量はデバッグUIで調整できる）
    m_smokeEmitAccumulator += smoke.emitPerSec * intensity * dt;
    if (m_smokeEmitAccumulator < 1.0f) return;

    // 出す位置をずらす向きは、モデルの軸の向きに左右されないよう、物理の向きとワールドのタイヤ位置から作る
    // 前: 物理と同じ向き（向き 0 度で +Z） / 外側: 後輪2つの中点から各タイヤへ向かう水平の向き
    const TransformData carPose = m_carController->GetRenderPose();
    const CarPartsTransforms parts = MakeCarPartsTransforms(m_objectTransforms);
    const DirectX::XMFLOAT3 rearLeft = GetPartWorldPos(parts.wheelRL, carPose);
    const DirectX::XMFLOAT3 rearRight = GetPartWorldPos(parts.wheelRR, carPose);

    float sinYaw = 0.0f, cosYaw = 1.0f;
    DirectX::XMScalarSinCos(&sinYaw, &cosYaw, DirectX::XMConvertToRadians(carPose.rotY));
    const DirectX::XMVECTOR forward = DirectX::XMVectorSet(sinYaw, 0.0f, cosYaw, 0.0f);
    const DirectX::XMVECTOR leftward = DirectX::XMVector3Normalize(DirectX::XMVectorSet(
        rearLeft.x - rearRight.x, 0.0f, rearLeft.z - rearRight.z, 0.0f));

    // 3方向のずらしをまとめた量（外側だけは左右で向きが変わるので、ループの中で足す）
    const DirectX::XMVECTOR commonOffset = DirectX::XMVectorAdd(
        DirectX::XMVectorScale(forward, smoke.offsetForward),
        DirectX::XMVectorSet(0.0f, smoke.offsetUp, 0.0f, 0.0f));

    while (m_smokeEmitAccumulator >= 1.0f)
    {
        m_smokeEmitAccumulator -= 1.0f;

        // 後輪2つから交互に出す
        const bool isLeft = m_smokeEmitLeft;
        m_smokeEmitLeft = !m_smokeEmitLeft;

        const DirectX::XMFLOAT3& wheelPos = isLeft ? rearLeft : rearRight;
        const DirectX::XMVECTOR outward = isLeft ? leftward : DirectX::XMVectorNegate(leftward);

        DirectX::XMFLOAT3 emitPos;
        DirectX::XMStoreFloat3(&emitPos, DirectX::XMVectorAdd(
            DirectX::XMVectorAdd(DirectX::XMLoadFloat3(&wheelPos), commonOffset),
            DirectX::XMVectorScale(outward, smoke.offsetOutward)));

        ParticleSystem::Instance().EmitTireSmoke(emitPos, velocity, intensity);
    }
}

void GameScene::UpdateTireMarks(float dt)
{
    TireMarkRenderer& renderer = TireMarkRenderer::Instance();
    renderer.Update(dt);
    if (!m_carController) return;

    const CarPartsTransforms parts = MakeCarPartsTransforms(m_objectTransforms);
    const float width = renderer.GetSettings().width;
    m_newTireMarks.clear();

    // 道の上にいる車だけ付ける（道かどうかはコースの点を順に調べるので、ドリフト中の車だけにする）
    const auto canMark = [this](const CarMotionState& motion)
        {
            return TireMarkEmitter::GetDriftStrength(motion) > 0.0f
                && m_stageManager.IsOnRoad({ motion.pose.posX, motion.pose.posY, motion.pose.posZ });
        };

    const CarMotionState local = m_carController->GetMotionState();
    m_localTireMarks.Update(local, parts, canMark(local), width, m_newTireMarks);

    // 他車も、描いている姿勢と速さから同じ計算で付ける（痕のための通信は要らない）
    const RemoteCarManager::CarMap& cars = m_remoteCars.GetCars();
    std::erase_if(m_remoteTireMarks, [&cars](const auto& entry) { return !cars.contains(entry.first); });
    for (const auto& [id, car] : cars)
    {
        const CarMotionState motion = car.drive->GetMotionState();
        const bool isVisible = !car.drive->IsTimeout();
        m_remoteTireMarks[id].Update(motion, parts, isVisible && canMark(motion), width, m_newTireMarks);
    }

    for (const TireMarkSegment& segment : m_newTireMarks)
    {
        renderer.Add(segment);
    }
}

// --------------------------------------------------------
// 描画
// --------------------------------------------------------
void GameScene::Draw(ID3D11DeviceContext* context)
{
    // 地面を先に描く
    m_stageManager.Draw(context, m_view, m_proj);

    // タイヤ痕（地面の上、車の下に見えるよう、この間に描く）
    TireMarkRenderer::Instance().Draw(context, m_view, m_proj);

    // 空
    m_skyBox->Draw(context, m_view, m_proj);

    // 自車
    for (auto& obj : m_gameObjects)
    {
        obj->Draw(context, m_view, m_proj);
    }

    // 他車（半透明のゴーストは空の後に描くので、空の上に正しく重なる）
    // 見比べ中は、届いたままの位置のゴーストは出さない（薄い車が2種類あると、どれが本当の位置か分からない）
    m_remoteCars.Draw(context, m_view, m_proj,
        NetworkDiagnosticsView().IsGhostVisible() && !m_compareDemo.IsEnabled());

    // 見比べ中は、bot の本当の位置に薄い車を重ねる
    m_compareDemo.Draw(context, m_view, m_proj, m_remoteCars);

    // ランプの光（車を全部描いた後に足す）
    GlowRenderer::Instance().Draw(context, m_view, m_proj);

    // アイテムの箱と置かれたオイル（少し透けるので、不透明な物体の後に描く）
    m_items.Draw(context, m_view, m_proj, Clock().NowMs());

    // パーティクルは半透明なので、不透明な物体をすべて描いた後に重ねる
    ParticleSystem::Instance().Draw(context, m_view, m_proj);
}

void GameScene::DrawUI(ID3D11DeviceContext* context)
{
    // UIを使う処理は、すべて null の確認の内側に置く
    if (m_gameUI)
    {
        const RaceState state = m_raceManager.GetState();

        // 走っている間は、持ち物と、スピン・取った人のお知らせを出す
        const bool isRacing = (state == RaceState::Go || state == RaceState::Racing);
        m_gameUI->UpdateItemHud(m_items.GetHudState(isRacing, Clock().NowMs()));

        // 見比べ中は、先読みの方式と本当の位置とのずれを上に出す
        m_gameUI->UpdateCompare(m_compareDemo.GetView(m_remoteCars.GetPredictionMode()));

        // スピード・ラップ・順位・アイテム
        m_gameUI->Draw(static_cast<int>(state));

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

    // 自分の回線が切れた場合の通知
    if (m_raceFlow.IsConnectionLost())
    {
        const IConnectionStatus& connection = ConnectionStatus();
        NetworkNoticeUI::Draw(
            NetworkNoticeUI::ToMessageText(connection.GetConnectionState(), connection.GetRejectReason()),
            "[Enter] / [A] でタイトルへ戻ります");
    }
}