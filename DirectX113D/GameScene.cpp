#include "GameScene.h"
#include "TimeManager.h"
#include "GameConfig.h"
#include "NetworkManager.h"
#include "SceneManager.h"
#include "ModelFactory.h"
#include "Input.h"
#include "StageEditorScene.h"
#include "CarController.h"
#include "CarFactory.h"
#include "CarVisualComponent.h"
#include "SkyBoxComponent.h"
#include "ShowcaseCarComponent.h"
#include "SpriteManager.h"
#include "ICarInput.h"
#include "TitleScene.h"
#include "LobbyScene.h"
#include "Sound.h"
#include "LightingManager.h"
#include "PostProcess.h"
#include "ParticleSystem.h"

#include <imgui.h>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <algorithm>
#include <cmath>

GameScene::~GameScene() 
{
	Input::Release();
	// アプリが消える直前に現在の値を保存する
	GameConfig::SaveTransformConfig(m_savePath, m_cameraComp, m_allOffset, m_objectTransforms);
}

void GameScene::Init(ID3D11Device* device)
{
    m_pDevice = device;
    Input::Create();
    TimeManager::Instance().Init();

    // 役割ごとに初期化を呼び出す
    InitStage();
    InitPlayer();
    InitCamera();
    InitUI();
    ParticleSystem::Instance().Clear();
}

void GameScene::Update()
{
    Input::Update();

    float dt = TimeManager::Instance().GetDeltaTime();

    // 役割ごとに更新処理を呼び出す
    UpdatePlayer(dt);
    UpdateNetworkAndCollision();
    UpdateCameraAndUI();
    // ドリフト中のタイヤスモーク
    UpdateTireSmoke(dt);
    ParticleSystem::Instance().Update(dt);
}

// --------------------------------------------------------
// 初期化関数の実装
// --------------------------------------------------------
void GameScene::InitStage()
{
    auto skyObject = std::make_unique<GameObject>();

    // GameObjectにSkyBoxコンポーネントを取り付け、初期化する
    auto skyComp = skyObject->AddComponent<SkyBoxComponent>();
    skyComp->InitSkyBox(m_pDevice, L"Asset/Texture/Sky.dds");

    // GameObjectのリストに登録する（これだけでUpdateもDrawも自動で呼ばれるようになります！）
    m_gameObjects.push_back(std::move(skyObject));

    // Jsonファイルを読み込む
    GameConfig::LoadTransformConfig(m_savePath, m_cameraEye, m_cameraTarget, m_cameraDistance, m_cameraHeight, m_allOffset, m_objectTransforms);

    // マップマネージャーの初期化
    m_stageManager.Init(m_pDevice, "Asset/Config/map.json");
    ModelFactory::Instance().GetType(m_pDevice, "#Plane");
}

void GameScene::InitPlayer()
{
    // スタート位置の取得
    DirectX::XMFLOAT3 startPos = { 0.0f, 1.0f, 0.0f };
    DirectX::XMFLOAT3 startRot = { 0.0f, 0.0f, 0.0f };

    // ロビー内のスロット順を取得する
    int myPlayerIndex = 0;
    if (MultiplayerManager::Instance().IsOnlineMode())
    {
        myPlayerIndex = MultiplayerManager::Instance().GetMyGridIndex();
    }

    // デバッグ用出力（黒いコンソール画面で 0, 1, 2, 3 が綺麗に分かれているか確認できます）
    std::cout << "[Grid Assign] My Client ID: " << (int)MultiplayerManager::Instance().GetMyClientId()
        << " -> Assigned Grid Index (Spawn): " << myPlayerIndex << std::endl;

    // 取得したグリッド番号に応じた専用の位置と向きをステージマネージャーから取得
    m_stageManager.GetStartPosition(myPlayerIndex, startPos, startRot);

    // JSONでロードされた前回の座標を上書きする
    m_allOffset.posX = startPos.x;
    m_allOffset.posY = startPos.y;
    m_allOffset.posZ = startPos.z;
    m_allOffset.rotY = startRot.y;

    // 車の生成直前の要素数を取得
    size_t carIdx = m_gameObjects.size();

    // 車の生成
    m_carController = CarFactory::CreatePlayerCar(m_pDevice, m_gameObjects, m_objectTransforms, &m_allOffset);

    // 生成された車体のポインタをメンバ変数に保存する
    m_playerCarObject = m_gameObjects[carIdx].get();

    // ゲーム開始時の位置を「過去の座標」としてセットしておく
    m_carController->SetOldPos(startPos);
    m_carController->SetOldBumperPos(m_carController->GetFrontBumperPos());

    // 行列の初期化
    m_world = DirectX::XMMatrixIdentity();

    // 車の見た目を管理するコンポーネント
    auto visualComp = m_gameObjects[carIdx]->AddComponent<CarVisualComponent>();
    visualComp->SetupVisuals(&m_allOffset, m_carController);

    // GameObjectsに格納されている各パーツを登録
    visualComp->AddTarget(CarPartType::Body, m_gameObjects[carIdx].get(), &m_objectTransforms["Car"]);
    if (m_gameObjects.size() > carIdx + 1) visualComp->AddTarget(CarPartType::WheelFL, m_gameObjects[carIdx + 1].get(), &m_objectTransforms["Wheel_FL"]);
    if (m_gameObjects.size() > carIdx + 2) visualComp->AddTarget(CarPartType::WheelFR, m_gameObjects[carIdx + 2].get(), &m_objectTransforms["Wheel_FR"]);
    if (m_gameObjects.size() > carIdx + 3) visualComp->AddTarget(CarPartType::WheelRL, m_gameObjects[carIdx + 3].get(), &m_objectTransforms["Wheel_RL"]);
    if (m_gameObjects.size() > carIdx + 4) visualComp->AddTarget(CarPartType::WheelRR, m_gameObjects[carIdx + 4].get(), &m_objectTransforms["Wheel_RR"]);

    // レース管理マネージャーの初期化
    m_raceManager.Init(&m_stageManager, m_carController, &m_allOffset);
}

void GameScene::InitCamera()
{
    // カメラの生成と初期化
    m_cameraObject = std::make_unique<GameObject>();
    m_cameraComp = m_cameraObject->AddComponent<CameraComponent>();
    m_cameraComp->InitCamera(1280.0f, 720.0f);
    m_cameraComp->GetDistance() = m_cameraDistance;
    m_cameraComp->GetHeight() = m_cameraHeight;

    // カメラに追従ターゲットをセット（自車のモデルのポインタ、ベース回転、ローカル回転）
    if (m_playerCarObject != nullptr)
    {
        m_cameraComp->SetFollowTarget(m_playerCarObject, &m_allOffset.rotY, &m_objectTransforms["Car"].rotY);
    }

    // JSONから読み込んだ値をCameraに反映
    m_cameraComp->GetEye() = m_cameraEye;
    m_cameraComp->GetTarget() = m_cameraTarget;
}

void GameScene::InitUI()
{
    // スピードメーターの初期化
    m_gameUI = std::make_unique<GameSceneUI>();

    m_gameUI->Init(m_pDevice);

    // UIマネージャーに監視対象のポインタを渡す
    m_debugUIManager.Init(m_pDevice, m_carController, m_cameraComp, &m_allOffset, &m_objectTransforms, m_savePath, &MultiplayerManager::Instance());

    Sound::Instance().Stop(SOUND_LABEL::TitleBGM);
}

// --------------------------------------------------------
// 更新関数の実装
// --------------------------------------------------------
void GameScene::UpdatePlayer(float dt)
{
    if (!m_carController) return;

    // レース・マップの判定更新
    m_raceManager.Update();
    m_stageManager.Update();

    RaceState currentState = m_raceManager.GetState();

    // ステートごとに分割
    switch (currentState)
    {
    case RaceState::WaitSync:     ProcessWaitSyncState(dt);     break;
    case RaceState::Countdown:    ProcessCountdownState(dt);    break;
    case RaceState::Go:           ProcessGoState(dt);           break;
    case RaceState::Ranking:      ProcessRankingState();        break;
    case RaceState::ResultSelect: ProcessResultSelectState();   break;
    default: break;
    }

    // 自車の物理挙動・入力処理の更新
    m_carController->Update(dt);
    for (auto& obj : m_gameObjects) obj->Update();

    // 完走判定などの共通ロジック
    ProcessRaceTransitionLogic(currentState);

    // 自分のローカルGOALタイマーを進める
    if (m_localGoalTimer > 0.0f)
    {
        m_localGoalTimer -= dt;
    }
}

void GameScene::ProcessWaitSyncState(float dt)
{
    // 自分の操作をロック
    m_carController->SetControlEnabled(false);

    // 車の真正面からスタートし後ろへ回り込む演出
    if (m_isFirstFrame)
    {
        float carYawRad = DirectX::XMConvertToRadians(m_allOffset.rotY);
        // 真正面だと左右のどちらに回るかブレるため、約170度からスタートする
        m_cameraComp->SetCurrentYaw(carYawRad + 3.0f);
        m_cameraComp->SnapToTarget();
        m_cameraComp->SetCinematicMode(true);
        m_isFirstFrame = false;
    }

    float timer = m_raceManager.GetCountdownTimer() - dt;
    m_raceManager.SetCountdownTimer(timer);

    // 全員が揃わない場合に待ち続ける最大時間（秒）
    constexpr float MAX_SYNC_WAIT_SEC = 10.0f;

    // マルチプレイの場合の同期確認
    bool isNetworkReady = true;
    if (MultiplayerManager::Instance().IsOnlineMode())
    {
        int currentPlayers = static_cast<int>(MultiplayerManager::Instance().GetNetworkCars().size()) + 1;
        int targetPlayers = MultiplayerManager::Instance().GetReadyPlayerCount();
        if (currentPlayers < targetPlayers) isNetworkReady = false;

        // 誰かが接続を落とした場合に永久に待ち続けるのを防ぐ安全弁
        // 遅れて参加した車はレース中に合流するため、待たずに進行して問題ない
        if (timer <= -MAX_SYNC_WAIT_SEC)
        {
            std::cout << "[Network] Sync wait timed out. Starting race with "
                << currentPlayers << " / " << targetPlayers << " players." << std::endl;
            isNetworkReady = true;
        }
    }

    // 全員のロードが完了かつ演出の最低保証時間(3秒)が経過したら次へ
    if (isNetworkReady && timer <= 0.0f)
    {
        m_cameraComp->SetCinematicMode(false);
        m_raceManager.SetCountdownTimer(2.99f);
        m_raceManager.SetState(RaceState::Countdown);

        // カウントダウン開始の３の音を鳴らす
        Sound::Instance().Play(SOUND_LABEL::CountdownSE);
    }
}

void GameScene::ProcessCountdownState(float dt)
{
    float oldTimer = m_raceManager.GetCountdownTimer();
    float timer = oldTimer - dt;
    m_raceManager.SetCountdownTimer(timer);

    // タイマーの秒数が切り替わった瞬間に2、１の音を鳴らす
    int oldSecond = static_cast<int>(oldTimer);
    int newSecond = static_cast<int>(timer);
    if (oldSecond != newSecond && newSecond >= 0)
    {
        Sound::Instance().Play(SOUND_LABEL::CountdownSE);
    }

    if (timer <= 0.0f)
    {
        // 0秒になったらGO!!へ移行し、操作を解禁する
        m_raceManager.SetState(RaceState::Go);
        m_carController->SetControlEnabled(true);

        // GO!!の音を鳴らす
        Sound::Instance().Play(SOUND_LABEL::GoSE);

        // カウントダウンが終わった瞬間にゲームBGMスタート！
        Sound::Instance().Play(SOUND_LABEL::GameBGM);
    }
}

void GameScene::ProcessGoState(float dt)
{
    float timer = m_raceManager.GetCountdownTimer() - dt;
    m_raceManager.SetCountdownTimer(timer);

    if (timer <= -1.0f)
    {
        m_raceManager.SetState(RaceState::Racing);
    }
}

void GameScene::ProcessRankingState()
{
    if (Input::GetKeyTrigger(VK_RETURN) || Input::GetButtonTrigger(XINPUT_A))
    {
        m_raceManager.SetState(RaceState::ResultSelect);
    }
}

void GameScene::ProcessResultSelectState()
{
    // カーソル移動
    float stickY = Input::GetLeftAnalogStick().y;
    bool upInput = Input::GetKeyTrigger(VK_UP) || Input::GetButtonTrigger(XINPUT_UP) || (stickY > 0.5f && !m_stickMoved);
    bool downInput = Input::GetKeyTrigger(VK_DOWN) || Input::GetButtonTrigger(XINPUT_DOWN) || (stickY < -0.5f && !m_stickMoved);

    if (upInput)
    {
        // カーソル音
        Sound::Instance().Play(SOUND_LABEL::CursorSE);
        m_resultCursorIndex--;
        if (m_resultCursorIndex < 0) m_resultCursorIndex = 2;
        m_stickMoved = true;
    }
    else if (downInput)
    {
        // カーソル音
        Sound::Instance().Play(SOUND_LABEL::CursorSE);
        m_resultCursorIndex++;
        if (m_resultCursorIndex > 2) m_resultCursorIndex = 0;
        m_stickMoved = true;
    }

    if (std::abs(stickY) < 0.2f) m_stickMoved = false;

    // シーン遷移処理
    if (Input::GetKeyTrigger(VK_RETURN) || Input::GetButtonTrigger(XINPUT_A))
    {
        // 決定音
        Sound::Instance().Play(SOUND_LABEL::DecisionSE);
        Sound::Instance().Stop(SOUND_LABEL::AcceleratorSE);
        Sound::Instance().Stop(SOUND_LABEL::CurveSE); 
		// ゲームBGMを止める
        Sound::Instance().Stop(SOUND_LABEL::GameBGM);
        if (m_resultCursorIndex == 0)
        {
            MultiplayerManager::Instance().Release();
            MultiplayerManager::Instance().SetOnlineMode(false);
            MultiplayerManager::Instance().ResetLobbyState();
            SceneManager::Instance().ChangeScene(new TitleScene(), m_pDevice);
        }
        else if (m_resultCursorIndex == 1)
        {
            MultiplayerManager::Instance().Release();
            MultiplayerManager::Instance().SetOnlineMode(false);
            MultiplayerManager::Instance().ResetLobbyState();
            SceneManager::Instance().ChangeScene(new LobbyScene(), m_pDevice);
        }
        else if (m_resultCursorIndex == 2)
        {
            if (MultiplayerManager::Instance().IsOnlineMode())
            {
                // マルチプレイ再戦
                SceneManager::Instance().ChangeScene(new LobbyScene(), m_pDevice);
            }
            else
            {
                // ソロモード再戦
                SceneManager::Instance().ChangeScene(new GameScene(), m_pDevice);
            }
        }
    }
}

void GameScene::ProcessRaceTransitionLogic(RaceState currentState)
{
    auto& raceData = m_carController->GetRaceData();

    // 現在レース中で、かつ3周走り終えた瞬間
    if ((currentState == RaceState::Racing || currentState == RaceState::Finished)
        && raceData.GetCurrentLap() > 3 && !raceData.IsFinished())
    {
        raceData.SetFinished(true); // 完走フラグを立てる

        // ゴールした瞬間に歓声やファンファーレを鳴らす
        Sound::Instance().Play(SOUND_LABEL::GoalSE);

        // 自分の画面のGOALアニメーションだけをスタートさせる
        m_localGoalTimer = 3.0f;

        // プレイヤー操作からAI自動運転に差し替える
        m_carController->SetInputStrategy(std::make_unique<AIInput>());
    }
    // タイムアップ時にまだ完走していなかった場合
    else if (currentState == RaceState::Ranking && !raceData.IsFinished())
    {
        raceData.SetFinished(true);
        m_carController->SetInputStrategy(std::make_unique<AIInput>());
    }
}

void GameScene::UpdateNetworkAndCollision()
{
    if (!m_carController) return;

    // ヒットイベントを受信して適用する
    auto hitEvents = MultiplayerManager::Instance().GetAndClearHitEvents();
    for (const auto& hit : hitEvents)
    {
        // すでにローカル側で衝突判定を行って無敵になっている場合は二重処理しない
        if (!m_carController->IsInvincible())
        {
            m_carController->AddKnockback(hit.knockbackX, hit.knockbackZ);
            m_carController->SetInvincibleTimer(15); // 通信で受けた場合も無敵化
        }
    }

    bool isOnRoad = m_raceManager.GetIsOnRoad();
    // 自車が完走しているかどうかのフラグを取得
    bool isFinished = m_carController->GetRaceData().IsFinished();

    // 自分の現在のラップ数を取得する
    // 相手がマイナスを正しく受け取れるように +2 して送る
    uint8_t vLapToSend = static_cast<uint8_t>(m_carController->GetRaceData().GetVirtualLap() + 2);

    //自分の持っているゴールタイムを取得する (未ゴールなら0.0fが入る)
    float myFinishTime = m_raceManager.GetPlayerFinishTime(m_carController->GetId());

    // std::mapの中身を専用の構造体に詰め替える
    CarPartsTransforms parts;
    parts.body = m_objectTransforms["Car"];
    parts.wheelFL = m_objectTransforms["Wheel_FL"];
    parts.wheelFR = m_objectTransforms["Wheel_FR"];
    parts.wheelRL = m_objectTransforms["Wheel_RL"];
    parts.wheelRR = m_objectTransforms["Wheel_RR"];

    // 自車の状態を1つの構造体にまとめてからネットワーク層へ渡す
    LocalCarSnapshot local;
    local.transform = m_allOffset;
    local.velX = m_carController->GetVelocityX();
    local.velZ = m_carController->GetVelocityZ();
    local.steerAngle = m_carController->GetSteer();
    local.isOnRoad = isOnRoad;
    local.isFinished = isFinished;
    local.lap = vLapToSend;
    local.finishTime = myFinishTime;

    // 自車の最新状態を送信し、他車の状態を同期する
    MultiplayerManager::Instance().SyncGameState(m_pDevice, local, parts);

    // ゲーム側で当たり判定とノックバック処理を行う
    NetworkCollisionManager::ResolveCollisions(m_carController.get(), m_allOffset, MultiplayerManager::Instance());
}

void GameScene::UpdateCameraAndUI()
{
    if (m_carController && m_gameUI)
    {
        // スピードメーターの更新
        float vx = m_carController->GetVelocityX();
        float vz = m_carController->GetVelocityZ();
        float speedMagnitude = std::hypot(vx, vz);
        float calculatedSpeed = MAX_SPEED_KMH * (1.0f - std::exp(-speedMagnitude * ACCELERATION_CURVE));
        int speedKmH = std::clamp(static_cast<int>(calculatedSpeed), 0, static_cast<int>(MAX_SPEED_KMH));
        m_gameUI->UpdateSpeed(speedKmH);

        // ラップカウンターの更新
        auto& raceData = m_carController->GetRaceData();
        int currentLap = raceData.GetCurrentLap(); // 現在の周回数を取得

        // 最初の周は内部的に0になっているかもしれないので、UI上は1周目として表示する
        if (currentLap == 0) currentLap = 1;

        m_gameUI->UpdateLap(currentLap);

        // 順位の更新
        int currentRank = raceData.GetCurrentRank();
        m_gameUI->UpdateRank(currentRank);

        // UIのテスト再生用タイマーを進める
        m_gameUI->Update(TimeManager::Instance().GetDeltaTime());

        // ランキングUI用のアニメーションタイマーを進める
        bool isRanking = (m_raceManager.GetState() == RaceState::Ranking);
        m_gameUI->UpdateRankingTimer(TimeManager::Instance().GetDeltaTime(), isRanking);
    }

    m_cameraObject->Update();
    m_view = m_cameraComp->GetView();
    m_proj = m_cameraComp->GetProj();

    if (m_cameraComp)
    {
        LightingManager::Instance().SetCameraPos(m_cameraComp->GetEye());
    }

    // 速度に応じた演出量をポストプロセスへ渡す
    if (auto* pp = PostProcessAccess::Get())
    {
        // car_physics.json の max_speed(57.5) を上限として正規化する
        constexpr float MAX_SPEED = 57.5f;
        const float speed = std::hypot(m_carController->GetVelocityX(), m_carController->GetVelocityZ());
        pp->SetSpeed(speed / MAX_SPEED);
    }

#ifdef _DEBUG
    m_debugUIManager.Draw();
    if (m_gameUI) m_gameUI->DrawImGui();
#endif
}

DirectX::XMFLOAT3 GameScene::GetPartWorldPos(const TransformData& localTransform) const
{
    // CarVisualComponentと同じ合成順にすることで、実際のタイヤ位置と一致させる
    const DirectX::XMMATRIX mLocal =
        DirectX::XMMatrixTranslation(localTransform.posX, localTransform.posY, localTransform.posZ);

    const DirectX::XMMATRIX mAll =
        DirectX::XMMatrixScaling(m_allOffset.scale, m_allOffset.scale, m_allOffset.scale) *
        DirectX::XMMatrixRotationRollPitchYaw(
            DirectX::XMConvertToRadians(m_allOffset.rotX),
            DirectX::XMConvertToRadians(m_allOffset.rotY),
            DirectX::XMConvertToRadians(m_allOffset.rotZ)) *
        DirectX::XMMatrixTranslation(m_allOffset.posX, m_allOffset.posY, m_allOffset.posZ);

    DirectX::XMFLOAT3 result;
    DirectX::XMStoreFloat3(&result, (mLocal * mAll).r[3]);
    return result;
}

void GameScene::UpdateTireSmoke(float dt)
{
    if (!m_carController || !m_carController->IsDrifting()) return;

    // 滑りの強さを 0.0〜1.0 に正規化する
    // 閾値ちょうどでは薄く、大きく滑るほど濃くなる
    const float lateral = std::abs(m_carController->GetLateralSpeed());
    const float intensity = std::clamp((lateral - CarPhysics::SLIDE_THRESHOLD) / 15.0f, 0.15f, 1.0f);

    const DirectX::XMFLOAT3 velocity = {
        m_carController->GetVelocityX() * 60.0f, // フレーム単位の速度を秒速へ変換
        0.0f,
        m_carController->GetVelocityZ() * 60.0f
    };

    // 1秒あたりの発生数を滑りの強さで変える
    constexpr float EMIT_PER_SEC = 70.0f;
    m_smokeEmitAccumulator += EMIT_PER_SEC * intensity * dt;

    while (m_smokeEmitAccumulator >= 1.0f)
    {
        m_smokeEmitAccumulator -= 1.0f;

        // 後輪2つから交互に出す
        const TransformData& wheel = (m_smokeEmitLeft)
            ? m_objectTransforms.at("Wheel_RL")
            : m_objectTransforms.at("Wheel_RR");
        m_smokeEmitLeft = !m_smokeEmitLeft;

        ParticleSystem::Instance().EmitTireSmoke(GetPartWorldPos(wheel), velocity, intensity);
    }
}

// --------------------------------------------------------
// 描画の実装
// --------------------------------------------------------
void GameScene::Draw(ID3D11DeviceContext* context)
{
    for (auto& obj : m_gameObjects)
    {
        obj->Draw(context, m_view, m_proj);
    }
    // 地面を描画
    m_stageManager.Draw(context, m_view, m_proj);

    // 他車の描画
    MultiplayerManager::Instance().Draw(context, m_view, m_proj);

    // パーティクルは半透明なので、不透明な物体をすべて描いた後に重ねる
    ParticleSystem::Instance().Draw(context, m_view, m_proj);
}

void GameScene::DrawUI(ID3D11DeviceContext* context)
{
    // 2D UIの描画
    SpriteManager::Instance().Begin();
    for (int i = 0; i < 3; ++i)
    {
        m_gameUI->Draw(static_cast<int>(m_raceManager.GetState()));
    }

    // カウントダウンとゴールとランキングのアニメーション描画
    if (m_gameUI)
    {
        // スタート時の描画
        m_gameUI->DrawCountdown(
            static_cast<int>(m_raceManager.GetState()),
            m_raceManager.GetCountdownTimer()
        );

        // ゴール時の描画
        if (m_localGoalTimer > 0.0f)
        {
            m_gameUI->DrawGoal(m_localGoalTimer);
        }

        if (m_raceManager.GetState() == RaceState::Ranking)
        {
            m_gameUI->DrawRanking(m_raceManager.GetFinalRanking(), m_raceManager.GetFinalTimes());
        }
        else if (m_raceManager.GetState() == RaceState::ResultSelect)
        {
            m_gameUI->DrawResultSelect(m_resultCursorIndex);
        }
    }

    SpriteManager::Instance().End();
}