#include "GameScene.h"
#include "TimeManager.h"
#include "GameConfig.h"
#include "NetworkClock.h"
#include "SceneManager.h"
#include "ModelFactory.h"
#include "Input.h"
#include "StageEditorScene.h"
#include "CarController.h"
#include "CarFactory.h"
#include "CarPartsTransforms.h"
#include "SkyBoxComponent.h"
#include "SpriteManager.h"
#include "ICarInput.h"
#include "TitleScene.h"
#include "LobbyScene.h"
#include "Sound.h"
#include "LightingManager.h"
#include "PostProcess.h"
#include "ParticleSystem.h"
#include "NetworkNoticeUI.h"
#include "MathUtility.h"
#include "ReplayScene.h"
#include "LocalBotManager.h"

#include <imgui.h>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <algorithm>
#include <cmath>

GameScene::~GameScene()
{
    // シーンを抜けるときに振動を持ち越さない
    Input::StopVibration();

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
    TimeManager::Instance().Init();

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
    MultiplayerManager::Instance().SetCarParams(remoteCarParams);

    // リプレイの記録を始める（車の性能のハッシュも残し、再生する時に同じ性能かを確かめる）
    m_replayRecorder.Begin(MultiplayerManager::Instance().GetMyClientId(), CarPhysics::HashParams(remoteCarParams));

    // 車とカメラの生成後に行う
    m_raceFlow.Init(&m_raceManager, m_carController, m_cameraComp, &m_allOffset, m_pDevice);

    ParticleSystem::Instance().Clear();

    // ゲームの中の bot にコースを渡す（bot はこれでスタート位置に並び、読み込みの完了を伝える）
    LocalBotManager::Instance().SetCourse(m_stageManager);

    // 重い初期化がすべて終わってから伝える（サーバーは全員分そろうのを待ってGOの時刻を決める）
    MultiplayerManager::Instance().NotifyLoadComplete();
}

void GameScene::Update()
{
    Input::Update();

    const float dt = TimeManager::Instance().GetDeltaTime();

    // このフレームの時刻は1回だけ読む（物理のステップの時刻と、表示の時刻を同じ基準で決める）
    const uint32_t frameNowMs = NetworkClock::NowMs();

    // 1フレームの流れ
    // ・受信は物理の前：衝突判定で他車の最新の状態を使う
    // ・判定と送信は物理の後：できたての状態と、それで求めた進行度をそろえて送る
    // ・表示は最後：自車も他車も「今 − 1ステップ」の時刻にそろえる
    UpdateRaceFlow(dt);
    UpdateReplay();
    ReceiveNetwork();
    UpdateItems(frameNowMs);
    UpdatePhysics(dt, frameNowMs);
    UpdateRaceJudge(dt);
    SendLocalCar();
    UpdateVisuals(frameNowMs);
    UpdateCameraAndUI();
    UpdateTireSmoke(dt);
    ParticleSystem::Instance().Update(dt);
}

// --------------------------------------------------------
// 初期化
// --------------------------------------------------------
void GameScene::InitStage()
{
    auto skyObject = std::make_unique<GameObject>();

    // GameObjectにSkyBoxコンポーネントを取り付け、初期化する
    auto skyComp = skyObject->AddComponent<SkyBoxComponent>(m_pDevice);

    // リストに登録すれば Update と Draw が自動で呼ばれる
    m_gameObjects.push_back(std::move(skyObject));

    // Jsonファイルを読み込む
    GameConfig::LoadTransformConfig(m_savePath, m_cameraEye, m_cameraTarget, m_cameraDistance, m_cameraHeight, m_allOffset, m_objectTransforms);

    // マップの初期化
    m_stageManager.Init(m_pDevice, "Asset/Config/map.json");
    ModelFactory::Instance().GetType(m_pDevice, "#Plane");

    // アイテムの箱は、コースの中心線をもとに置く（コースを読み込んだ後）
    m_itemBoxes.Init(m_pDevice, m_stageManager);
    m_oilRenderer.Init(m_pDevice);
}

void GameScene::InitPlayer()
{
    DirectX::XMFLOAT3 startPos = { 0.0f, 1.0f, 0.0f };
    DirectX::XMFLOAT3 startRot = { 0.0f, 0.0f, 0.0f };

    // ロビー内のスロット順を取得する
    int myPlayerIndex = 0;
    if (MultiplayerManager::Instance().IsOnlineMode())
    {
        myPlayerIndex = MultiplayerManager::Instance().GetMyGridIndex();
    }

    std::cout << "[Grid Assign] My Client ID: " << (int)MultiplayerManager::Instance().GetMyClientId()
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
        m_pDevice, &m_allOffset, m_objectTransforms, MultiplayerManager::Instance().GetMyClientId());
    m_playerCarObject = playerCar.get();
    m_carController = playerCar->GetComponent<CarController>();
    m_gameObjects.push_back(std::move(playerCar));

    // ゲーム開始時の位置を過去の座標としてセットしておく
    m_carController->SetOldPos(startPos);
    m_carController->SetOldBumperPos(m_carController->GetFrontBumperPos());

    // レースの判定は物理側の姿勢で行う。サーバーの着順を何Pで出すかは、開始時点の並びから求める
    m_raceManager.Init(&m_stageManager, m_carController, &m_allOffset,
        [](uint8_t clientId) { return MultiplayerManager::Instance().GetRaceSlot(clientId); });
}

void GameScene::InitUI()
{
    m_gameUI = std::make_unique<GameSceneUI>();
    m_gameUI->Init(m_pDevice);

    // デバッグUIに監視対象を渡す
    m_debugUIManager.Init(m_pDevice, m_carController, m_cameraComp, &m_allOffset,
        &m_objectTransforms, m_savePath, &MultiplayerManager::Instance(), &m_remoteCars, m_gameUI.get());

    Sound::Instance().Stop(SOUND_LABEL::TitleBGM);
}

void GameScene::InitCamera()
{
    m_cameraObject = std::make_unique<GameObject>();
    m_cameraComp = m_cameraObject->AddComponent<CameraComponent>(1280.0f, 720.0f);
    m_cameraComp->GetDistance() = m_cameraDistance;
    m_cameraComp->GetHeight() = m_cameraHeight;

    // 動き方の調整値（無ければ既定値のまま。距離と高さもあれば transform.json より優先する）
    CameraTuningFile::Load(CameraTuningFile::DEFAULT_PATH, m_cameraComp->GetTuning(),
        m_cameraComp->GetDistance(), m_cameraComp->GetHeight());

    // カメラは自車の GameObject を追う（見た目の部品が、補間した表示用の姿勢を書き込んでいる）
    if (m_playerCarObject != nullptr)
    {
        m_cameraComp->SetFollowTarget(m_playerCarObject);
    }

    // JSONから読み込んだ値をカメラに反映
    m_cameraComp->GetEye() = m_cameraEye;
    m_cameraComp->GetTarget() = m_cameraTarget;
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
        const auto& net = MultiplayerManager::Instance();
        const uint32_t goServerMs = net.GetGoServerTime().value_or(*goLocalMs);
        const uint32_t rttMs = net.IsOnlineMode() ? net.GetClock().GetBestRttMs() : 0;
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

    auto& net = MultiplayerManager::Instance();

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
    m_remoteCars.ApplyStates(net.GetArrivedCarStates(), MakeMeasureConditions(net.GetDiagnostics()),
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

        // 押し戻しまで終わった位置で、箱に触れたかを調べる（触れた瞬間の時刻はステップの中で補間する）
        CheckItemTouch(posBeforeStep, step);

        // オイルを踏んだかも、同じ位置と時刻で調べる（踏んだかは自分の画面で決める）
        CheckOilHit(step);

        // 押し戻しまで終わった、このステップの結果を記録する（リプレイでは物理を回さず、これをなぞる）
        m_replayRecorder.RecordLocalStep(step.timeMs, m_allOffset,
            m_carController->GetVelocityX(), m_carController->GetVelocityZ(), m_carController->GetCurrentInput());
    }
}

bool GameScene::AreItemsEnabled() const
{
    // オンラインは、時計合わせが済んでから（触れた時刻をサーバー時刻に直して送るため）
    const auto& net = MultiplayerManager::Instance();
    return !net.IsOnlineMode() || net.GetClock().IsSynced();
}

void GameScene::UpdateItems(uint32_t frameNowMs)
{
    if (!m_carController || !AreItemsEnabled()) return;

    // サーバーが決めた取り合いの結果を反映する（受信は ReceiveNetwork で済んでいる）。リプレイにも残す
    for (const ItemOutcome& outcome : MultiplayerManager::Instance().GetItemOutcomes())
    {
        ApplyItemOutcome(outcome, frameNowMs);
        m_replayRecorder.RecordItemResult(outcome, frameNowMs);
    }

    // 届いたオイルを出し、消える時刻が来たオイルを消す
    ApplyOilUpdates(frameNowMs);
    m_oils.RemoveExpired(frameNowMs);

    // 戻る時刻が来た箱を出す
    m_itemBoxes.Update(frameNowMs);

    // 取得中のゲージを進める。確定が来ないまま時間切れになった箱は、出し直す
    if (const std::optional<uint8_t> timedOutBox = m_itemSlot.Update(frameNowMs))
    {
        m_itemBoxes.MarkAvailable(*timedOutBox);
    }

    // 持っているアイテムを使う（操作できる間だけ。スピン中は使えない。ダッシュはこのフレームの物理から効く）
    const bool isUsePressed = Input::GetKeyTrigger(VK_E) || Input::GetButtonTrigger(XINPUT_LEFT_SHOULDER);
    if (!isUsePressed || !m_carController->IsControlEnabled() || m_carController->IsSpinning()) return;

    if (const std::optional<ItemKind> used = m_itemSlot.TryUse())
    {
        if (*used == ItemKind::Oil) PlaceOil(frameNowMs);
        else m_carController->StartBoost(frameNowMs + BOOST_DURATION_MS);
    }
}

void GameScene::PlaceOil(uint32_t nowLocalMs)
{
    // 車の真後ろに置く。この車はアクセルで (sin(向き), cos(向き)) と逆の向きへ進むので、後ろは +(sin, cos) の側
    // （置いた瞬間に自分で踏まない距離）
    const float yawRad = DirectX::XMConvertToRadians(m_allOffset.rotY);
    const DirectX::XMFLOAT3 pos = {
        m_allOffset.posX + std::sin(yawRad) * OIL_DROP_BEHIND,
        m_allOffset.posY,
        m_allOffset.posZ + std::cos(yawRad) * OIL_DROP_BEHIND };

    // 自分の画面には、サーバーの返事を待たずにすぐ出す（手応えを遅らせない）。オンラインならサーバーに伝える
    auto& net = MultiplayerManager::Instance();
    const uint8_t placeSeq = ++m_oilPlaceSeq;
    m_oils.AddOwn(net.GetMyClientId(), placeSeq, pos, nowLocalMs);
    net.SendOilPlace(placeSeq, pos, nowLocalMs);
}

void GameScene::CheckOilHit(const FixedStepInfo& step)
{
    if (!m_carController->IsControlEnabled() || m_carController->IsFinished() || m_carController->IsSpinning()) return;

    // 踏んだかは自分の画面で決める（オイルは動かないので先読みが要らず、自分の車の位置がいちばん正確なのはこの画面）
    const std::optional<OilHit> hit = m_oils.FindHit(m_allOffset.posX, m_allOffset.posZ, step.timeMs);
    if (!hit) return;

    m_carController->StartSpin(step.timeMs + OIL_SPIN_MS);
    m_oilNotice = OilNotice{ 0, step.timeMs + OIL_NOTICE_SHOW_MS };

    // サーバーに伝えて、置いた人にも知らせてもらう（自分が置いたばかりで、まだ番号の無いオイルは伝えない）
    if (hit->oilId) MultiplayerManager::Instance().SendOilHit(*hit->oilId, step.timeMs);
}

void GameScene::ApplyOilUpdates(uint32_t nowLocalMs)
{
    auto& net = MultiplayerManager::Instance();
    const uint8_t myId = net.GetMyClientId();

    for (const OilPlacement& placement : net.GetOilPlacements())
    {
        m_oils.Apply(placement, myId, nowLocalMs);
    }

    // 自分のオイルで誰かが滑ったら知らせる（滑った車の動きそのものは、その人の車の状態で届く）
    for (const OilHitNotice& hit : net.GetOilHits())
    {
        if (hit.victimId == myId) continue;
        if (m_oils.FindOwner(hit.oilId) != std::optional<uint8_t>(myId)) continue;
        m_oilNotice = OilNotice{ net.GetRaceSlot(hit.victimId) + 1, nowLocalMs + OIL_NOTICE_SHOW_MS };
    }
}

void GameScene::CheckItemTouch(const DirectX::XMFLOAT2& from, const FixedStepInfo& step)
{
    if (!AreItemsEnabled() || !m_carController->IsControlEnabled() || m_carController->IsFinished()) return;

    // 持っている間と、取得中は、箱を素通りする（箱も消えない）
    if (!m_itemSlot.CanPickUp()) return;

    const DirectX::XMFLOAT2 to = { m_allOffset.posX, m_allOffset.posZ };
    const std::optional<ItemBoxTouch> touch =
        m_itemBoxes.FindTouch(from, to, step.timeMs - FixedStepTimer::STEP_MS, step.timeMs);
    if (!touch) return;

    // 触れたらすぐ、仮に取った表示にする（箱を隠して、取得中のゲージを出す）。リプレイにも残す
    m_itemBoxes.MarkPending(touch->boxId);
    m_itemSlot.BeginPickup(touch->boxId, touch->touchLocalMs);
    m_replayRecorder.RecordItemTouch(touch->boxId, touch->touchLocalMs);

    auto& net = MultiplayerManager::Instance();
    if (net.IsOnlineMode())
    {
        // オンラインは、取ったかをサーバーが「触れた時刻」で決める。確定か取り消しが届くまで、ゲージで待つ
        net.SendItemClaim(touch->boxId, touch->touchLocalMs);
        return;
    }

    // ソロは取り合う相手がいないので、その場で確定する（箱は触れた時刻から決まった時間で戻る）
    ItemOutcome soloOutcome;
    soloOutcome.boxId = touch->boxId;
    soloOutcome.winnerId = net.GetMyClientId();
    soloOutcome.firstArrivedId = net.GetMyClientId();
    soloOutcome.respawnLocalMs = touch->touchLocalMs + ITEM_RESPAWN_MS;

    // 何が出るかは、ソロでは自分で決める（オンラインと同じ割合）
    std::uniform_int_distribution<int> percent(0, 99);
    soloOutcome.itemKind = (percent(m_soloDice) < OIL_CHANCE_PERCENT) ? ItemKind::Oil : ItemKind::Dash;

    m_itemBoxes.MarkTaken(soloOutcome.boxId, soloOutcome.respawnLocalMs);
    m_itemSlot.Confirm(soloOutcome.boxId, soloOutcome.itemKind);
    m_replayRecorder.RecordItemResult(soloOutcome, touch->touchLocalMs);
}

void GameScene::ApplyItemOutcome(const ItemOutcome& outcome, uint32_t nowLocalMs)
{
    const auto& net = MultiplayerManager::Instance();

    // 誰も取っていない（自分の請求を受け付けなかった）。仮に取った表示だけを取り消す
    if (!outcome.winnerId)
    {
        m_itemSlot.Cancel(outcome.boxId, false, nowLocalMs);
        m_itemBoxes.MarkAvailable(outcome.boxId);
        return;
    }

    // 箱は、サーバーが決めた時刻まで全員の画面で隠す
    m_itemBoxes.MarkTaken(outcome.boxId, outcome.respawnLocalMs);

    // 自分が取ったなら確定（ゲージが終わったら持ち物に入る）、取られたなら「取られた！」
    // 取得中の箱でなければ、どちらも何もしない
    if (*outcome.winnerId == net.GetMyClientId())
    {
        m_itemSlot.Confirm(outcome.boxId, outcome.itemKind);
    }
    else
    {
        m_itemSlot.Cancel(outcome.boxId, true, nowLocalMs);
    }

    // 時刻で決めたことで、届いた順とは違う人が取った時は、画面で知らせる
    if (outcome.firstArrivedId != *outcome.winnerId)
    {
        m_itemNotice = ItemDecisionNotice{
            net.GetRaceSlot(*outcome.winnerId) + 1,
            net.GetRaceSlot(outcome.firstArrivedId) + 1,
            nowLocalMs + ITEM_NOTICE_SHOW_MS };
    }
}

void GameScene::UpdateRaceJudge(float dt)
{
    if (!m_carController) return;

    // 他車とサーバーの結果は、通信の窓口からここで集めて渡す（RaceManager は通信を知らない）
    const auto& net = MultiplayerManager::Instance();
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
    m_stageManager.Update();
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

    MultiplayerManager::Instance().SendLocalCar(local);

    // 送ったパケットも記録する（リプレイで「相手の画面での自車」を再現するため）
    m_replayRecorder.RecordSentPackets(MultiplayerManager::Instance().GetSentCarPackets());
}

void GameScene::UpdateVisuals(uint32_t frameNowMs)
{
    // 物理は60Hz、描画はフレームごとなので、2つのステップの間のどこを描くかを自車に伝える
    // 混ぜた結果は、いつも「今 − 1ステップ」の時刻になる（FixedStepTimer::GetRenderTimeMs）
    if (m_carController)
    {
        m_carController->SetRenderAlpha(m_fixedStep.GetAlpha());
    }

    // 他車も自車と同じ時刻で描く（そろえないと、並んで走っていても他車だけ前に見える）
    m_remoteCars.UpdateDisplay(frameNowMs);

    // 見比べ中は、描いた他車と同じ時刻の bot の本当の位置を求めて、ずれを測る
    m_compareDemo.Update(m_remoteCars, frameNowMs);

    for (auto& obj : m_gameObjects)
    {
        obj->Update();
    }
}

void GameScene::UpdateCameraAndUI()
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
        m_gameUI->Update(TimeManager::Instance().GetDeltaTime());

        // ランキングUIのアニメーションタイマー
        bool isRanking = (m_raceManager.GetState() == RaceState::Ranking);
        m_gameUI->UpdateRankingTimer(TimeManager::Instance().GetDeltaTime(), isRanking);
    }

    // ダッシュ中はカメラの距離・高さ・画角を変える（量は camera.json）
    if (m_cameraComp && m_carController)
    {
        m_cameraComp->SetBoosting(m_carController->IsBoosting());
    }

    m_cameraObject->Update();
    m_view = m_cameraComp->GetView();
    m_proj = m_cameraComp->GetProj();

    if (m_cameraComp)
    {
        LightingManager::Instance().SetCameraPos(m_cameraComp->GetEye());
    }

    // 速度に応じた演出量をポストプロセスへ渡す
    if (auto* pp = PostProcessAccess::Get(); pp && m_carController)
    {
        // 車の最高速（car_physics.json の max_speed）を 1 として渡す。バック中は速度演出を出さない
        const float maxSpeed = m_carController->GetMaxSpeed();
        const float speed = m_carController->GetForwardDriveSpeed();
        pp->SetSpeed(maxSpeed > 0.0f ? speed / maxSpeed : 0.0f);

        // ダッシュの効きはカメラと同じ値を使う（始まりと終わりのなめらかさを camera.json でそろえる）
        if (m_cameraComp) pp->SetBoost(m_cameraComp->GetBoostBlend());
    }

    // F2 で見せるモードを切り替える（開発用の窓・右のパネル・下の通信モニターを全部隠す）
    if (Input::GetKeyTrigger(VK_F2))
    {
        m_isShowMode = !m_isShowMode;
    }

    // F3 で先読みの見比べ（見比べ中は 1〜4 で方式を切り替える）。見せるモードと一緒に使う想定
    m_compareDemo.HandleInput(m_remoteCars);

#if defined(_DEBUG) || defined(DRIFT_DEV_TOOLS)
    if (!m_isShowMode)
    {
        m_debugUIManager.Draw();
    }
#endif
}

void GameScene::UpdateStandingsUI()
{
    if (!m_gameUI || !m_carController) return;

    // 1行ずつ、何Pか・進行度・ID・回線の様子を集める。オンラインでなければ自分だけ（順位表は出ない）
    struct Entry { StandingRow row; float progress; uint8_t id; };
    std::vector<Entry> entries;

    auto& net = MultiplayerManager::Instance();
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
            if (const LocalBot* bot = LocalBotManager::Instance().FindByClientId(id))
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

// --------------------------------------------------------
// 描画
// --------------------------------------------------------
void GameScene::Draw(ID3D11DeviceContext* context)
{
    // 地面を先に描く
    m_stageManager.Draw(context, m_view, m_proj);

    // 空と自車
    for (auto& obj : m_gameObjects)
    {
        obj->Draw(context, m_view, m_proj);
    }

    // 他車（半透明のゴーストは空の後に描くので、空の上に正しく重なる）
    // 見比べ中は、届いたままの位置のゴーストは出さない（薄い車が2種類あると、どれが本当の位置か分からない）
    m_remoteCars.Draw(context, m_view, m_proj,
        MultiplayerManager::Instance().GetDiagnostics().IsGhostVisible() && !m_compareDemo.IsEnabled());

    // 見比べ中は、bot の本当の位置に薄い車を重ねる
    m_compareDemo.Draw(context, m_view, m_proj, m_remoteCars);

    // アイテムの箱（少し透けるので、不透明な物体の後に描く）
    if (AreItemsEnabled())
    {
        m_itemBoxes.Draw(context, m_view, m_proj, NetworkClock::NowMs());

        // 置かれたオイル（半透明。道の少し上に平たく描く）
        m_oilRenderer.Draw(context, m_view, m_proj, m_oils, NetworkClock::NowMs());
    }

    // パーティクルは半透明なので、不透明な物体をすべて描いた後に重ねる
    ParticleSystem::Instance().Draw(context, m_view, m_proj);
}

void GameScene::DrawUI(ID3D11DeviceContext* context)
{
    SpriteManager::Instance().Begin();

    // UIを使う処理は、すべて null の確認の内側に置く
    if (m_gameUI)
    {
        const RaceState state = m_raceManager.GetState();

        // 走っている間は、持ち物を左下に出す（2D の HUD と同じ画像の作りで描く）
        const uint32_t nowMs = NetworkClock::NowMs();
        const bool showItem = AreItemsEnabled() && m_carController && (state == RaceState::Go || state == RaceState::Racing);
        ItemView item;
        if (showItem)
        {
            item.state = m_itemSlot.GetState();
            item.pickupRate = m_itemSlot.GetPickupRate(nowMs);
            item.isBoosting = m_carController->IsBoosting();
            item.kind = m_itemSlot.GetKind();
        }
        m_gameUI->UpdateItem(showItem, item);

        // 「スピン！」「○P がスピン！」は、少しの間だけ出す
        std::optional<OilNoticeView> oilNotice;
        if (showItem && m_oilNotice && static_cast<int32_t>(nowMs - m_oilNotice->untilLocalMs) < 0)
        {
            oilNotice = OilNoticeView{ m_oilNotice->victimSlot };
        }
        m_gameUI->UpdateOilNotice(oilNotice);

        // 「届いた順なら○P、触った時刻で○P」は、少しの間だけ出す
        std::optional<ItemNoticeView> notice;
        if (showItem && m_itemNotice && static_cast<int32_t>(nowMs - m_itemNotice->untilLocalMs) < 0)
        {
            notice = ItemNoticeView{ m_itemNotice->winnerSlot, m_itemNotice->firstArrivedSlot };
        }
        m_gameUI->UpdateItemNotice(notice);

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
    }

    SpriteManager::Instance().End();

    // 結果の画面では、リプレイを見られることを知らせる
    if (m_raceFlow.CanRequestReplay())
    {
        DrawReplayHint();
    }

    // 自分の回線が切れた場合の通知
    if (m_raceFlow.IsConnectionLost())
    {
        const auto& net = MultiplayerManager::Instance();
        NetworkNoticeUI::Draw(
            NetworkNoticeUI::ToMessageText(net.GetConnectionState(), net.GetRejectReason()),
            "[Enter] / [A] でタイトルへ戻ります");
    }
}