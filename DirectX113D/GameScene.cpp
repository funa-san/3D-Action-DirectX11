#include "GameScene.h"
#include "TimeManager.h"
#include "GameConfig.h"
#include "NetworkManager.h"
#include "SceneManager.h"
#include "ModelFactory.h"
#include "Input.h"
#include "StageEditorScene.h"
#include "PhysicsManager.h"
#include "CarController.h"
#include "CarFactory.h"
#include "CarVisualComponent.h"
#include "SpriteManager.h"
#include "ICarInput.h"

#include <imgui.h>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <algorithm>

GameScene::~GameScene() 
{
	Input::Release();
	PhysicsManager::Instance().ClearScene();
	// アプリが消える直前に現在の値を保存する
	GameConfig::SaveTransformConfig(m_savePath, m_cameraComp, m_allOffset, m_objectTransforms);
}

void GameScene::Init(ID3D11Device* device)
{
    m_pDevice = device;
    Input::Create();
    TimeManager::Instance().Init();

    // 役割ごとに初期化を呼び出す
    InitPhysics();
    InitStage();
    InitPlayer();
    InitCamera();
    InitUI();
}

void GameScene::Update()
{
    Input::Update();

    // 毎フレーム時計を進める
    TimeManager::Instance().Update();
    float dt = TimeManager::Instance().GetDeltaTime();

    // 役割ごとに更新処理を呼び出す
    UpdatePhysics(dt);
    UpdatePlayer(dt);
    UpdateNetworkAndCollision();
    UpdateCameraAndUI();
}

// --------------------------------------------------------
// 初期化関数の実装
// --------------------------------------------------------
void GameScene::InitPhysics()
{
    // PhysXの初期化
    PhysicsManager::Instance().Init();
    physx::PxPhysics* physics = PhysicsManager::Instance().GetPhysics();
    physx::PxScene* scene = PhysicsManager::Instance().GetScene();

    if (physics && scene)
    {
        physx::PxMaterial* material = physics->createMaterial(0.5f, 0.5f, 0.5f);

        // 地面の生成
        physx::PxPlane plane(0.0f, 1.0f, 0.0f, 0.0f);
        physx::PxRigidStatic* groundPlane = physx::PxCreatePlane(*physics, plane, *material);
        groundPlane->setActorFlag(physx::PxActorFlag::eVISUALIZATION, true);
        scene->addActor(*groundPlane);
    }
}

void GameScene::InitStage()
{
    // スカイボックスの初期化
    m_pSkyBox = std::make_unique<SkyBox>();
    m_pSkyBox->Init(m_pDevice);

    // テクスチャロード
    m_pSkyBox->LoadTexture(m_pDevice, L"Asset/Texture/Sky.dds");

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

    // 車の生成
    m_carController = CarFactory::CreatePlayerCar(m_pDevice, m_gameObjects, m_objectTransforms, &m_allOffset, &m_carActor);

    // ゲーム開始時の位置を「過去の座標」としてセットしておく
    m_carController->SetOldPos(startPos);
    m_carController->SetOldBumperPos(m_carController->GetFrontBumperPos());

    // PhysXの座標もスタート地点に瞬間移動させる
    if (m_carActor)
    {
        physx::PxTransform pose = m_carActor->getGlobalPose();
        pose.p = physx::PxVec3(startPos.x, startPos.y, startPos.z);
        // クォータニオンを使ってY軸の回転をセット
        pose.q = physx::PxQuat(DirectX::XMConvertToRadians(startRot.y), physx::PxVec3(0.0f, 1.0f, 0.0f));
        m_carActor->setGlobalPose(pose);
    }

    // 行列の初期化
    m_world = DirectX::XMMatrixIdentity();

    // 車の見た目を管理するコンポーネント
    auto visualComp = m_gameObjects[0]->AddComponent<CarVisualComponent>();
    visualComp->SetupVisuals(&m_allOffset, m_carController);

    // GameObjectsに格納されている各パーツを登録
    visualComp->AddTarget(CarPartType::Body, m_gameObjects[0].get(), &m_objectTransforms["Car"]);
    if (m_gameObjects.size() > 1) visualComp->AddTarget(CarPartType::WheelFL, m_gameObjects[1].get(), &m_objectTransforms["Wheel_FL"]);
    if (m_gameObjects.size() > 2) visualComp->AddTarget(CarPartType::WheelFR, m_gameObjects[2].get(), &m_objectTransforms["Wheel_FR"]);
    if (m_gameObjects.size() > 3) visualComp->AddTarget(CarPartType::WheelRL, m_gameObjects[3].get(), &m_objectTransforms["Wheel_RL"]);
    if (m_gameObjects.size() > 4) visualComp->AddTarget(CarPartType::WheelRR, m_gameObjects[4].get(), &m_objectTransforms["Wheel_RR"]);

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
    m_cameraComp->SetFollowTarget(m_gameObjects[0].get(), &m_allOffset.rotY, &m_objectTransforms["Car"].rotY);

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
}

// --------------------------------------------------------
// 更新関数の実装
// --------------------------------------------------------
void GameScene::UpdatePhysics(float dt)
{
    // PhysXのシミュレーション更新
    physx::PxScene* scene = PhysicsManager::Instance().GetScene();
    if (scene)
    {
        // 動的に計算されたdtを渡す
        scene->simulate(dt);
        scene->fetchResults(true);

        // 物理演算された車の位置を、描画用の m_allOffset にコピーする
        if (m_carActor)
        {
            physx::PxTransform pose = m_carActor->getGlobalPose();
            // 落下のテスト用に、高さ(Y)だけを同期させる
            m_allOffset.posY = pose.p.y + 0.1f;
        }
    }
}

void GameScene::UpdatePlayer(float dt)
{
    if (!m_carController) return;

    // レースの判定
    m_raceManager.Update();

    // Map更新もワールド座標
    m_stageManager.Update();

    // 完全同期スタートロジック
    RaceState currentState = m_raceManager.GetState();

    if (currentState == RaceState::WaitSync)
    {
        // 自分の操作をロック
        m_carController->SetControlEnabled(false);

        // 車の真正面からスタートし後ろへ回り込む
        if (m_isFirstFrame)
        {
            float carYawRad = DirectX::XMConvertToRadians(m_allOffset.rotY);

            // 真正面だと左右のどちらに回るかブレるため、約170度からスタートする
            m_cameraComp->SetCurrentYaw(carYawRad + 3.0f);

            // カメラをその角度の位置へ一瞬でワープさせ、そこから演出を始める
            m_cameraComp->SnapToTarget();
            m_cameraComp->SetCinematicMode(true);

            // バグ防止：1回だけ実行するためのフラグを折る
            m_isFirstFrame = false;
        }

        // カメラが回り切るまではタイマーを減らし続ける
        float timer = m_raceManager.GetCountdownTimer() - dt;
        m_raceManager.SetCountdownTimer(timer);

        // マルチプレイの場合の同期確認
        bool isNetworkReady = true;
        if (MultiplayerManager::Instance().IsOnlineMode())
        {
            int currentPlayers = MultiplayerManager::Instance().GetNetworkCars().size() + 1;
            // ロビーにいる人数を目標人数とする
            int targetPlayers = MultiplayerManager::Instance().GetReadyPlayerCount();
            if (currentPlayers < targetPlayers) isNetworkReady = false;
        }

        // 全員のロードが完了かつ演出の最低保証時間(3秒)が経過したら次へ
        if (isNetworkReady && timer <= 0.0f)
        {
            m_cameraComp->SetCinematicMode(false);

            // カウントダウンUI用にタイマーを再セット (ジャスト3秒)
            m_raceManager.SetCountdownTimer(2.99f);
            m_raceManager.SetState(RaceState::Countdown);
        }
    }
    else if (currentState == RaceState::Countdown)
    {
        // タイマーを減らす
        float timer = m_raceManager.GetCountdownTimer() - dt;
        m_raceManager.SetCountdownTimer(timer);

        if (timer <= 0.0f)
        {
            // 0秒になったらGO!!へ移行し、操作を解禁する
            m_raceManager.SetState(RaceState::Go);
            m_carController->SetControlEnabled(true);
        }
    }
    else if (currentState == RaceState::Go)
    {
        // GO!!の表示時間（マイナス1秒まで表示する）
        float timer = m_raceManager.GetCountdownTimer() - dt;
        m_raceManager.SetCountdownTimer(timer);

        if (timer <= -1.0f)
        {
            m_raceManager.SetState(RaceState::Racing);
        }
    }

    // 自車の物理挙動・入力処理の更新
    m_carController->Update(dt);

    for (auto& obj : m_gameObjects) obj->Update();

    //　ゴール判定と状態遷移
    auto& raceData = m_carController->GetRaceData();

    // 現在レース中で、かつ3周走り終えた瞬間
    if (currentState == RaceState::Racing && raceData.GetCurrentLap() > 3 && !raceData.IsFinished())
    {
        raceData.SetFinished(true); // 完走フラグを立てる

        // レース管理の状態をFinishedに変更する
        m_raceManager.SetState(RaceState::Finished);

        // GOAL UIのアニメーション用に、タイマーを3.0秒にセットする
        m_raceManager.SetCountdownTimer(3.0f);

        // プレイヤー操作からAI自動運転に差し替える
        m_carController->SetInputStrategy(std::make_unique<AIInput>());
    }
    // ゴール後の処理
    else if (currentState == RaceState::Finished)
    {
        // GOAL UIを徐々にフェードアウト・ズームさせるために、タイマーを減らし続ける
        float timer = m_raceManager.GetCountdownTimer() - dt;
        m_raceManager.SetCountdownTimer(timer);
    }
}

void GameScene::UpdateNetworkAndCollision()
{
    if (!m_carController) return;

    // 他車からの攻撃（ヒットイベント）を受信して適用する
    auto hitEvents = MultiplayerManager::Instance().GetAndClearHitEvents();
    for (const auto& hit : hitEvents)
    {
        m_carController->AddKnockback(hit.knockbackX, hit.knockbackZ);
    }

    bool isOnRoad = m_raceManager.GetIsOnRoad();
    // 自車が完走しているかどうかのフラグを取得
    bool isFinished = m_carController->GetRaceData().IsFinished();

    // 自分の現在のラップ数を取得する
    // 相手がマイナスを正しく受け取れるように +2 して送る
    uint8_t vLapToSend = static_cast<uint8_t>(m_carController->GetRaceData().GetVirtualLap() + 2);

    // std::mapの中身を専用の構造体に詰め替える
    CarPartsTransforms parts;
    parts.body = m_objectTransforms["Car"];
    parts.wheelFL = m_objectTransforms["Wheel_FL"];
    parts.wheelFR = m_objectTransforms["Wheel_FR"];
    parts.wheelRL = m_objectTransforms["Wheel_RL"];
    parts.wheelRR = m_objectTransforms["Wheel_RR"];

    // 自車の最新状態を送信し、他車の状態を同期する
    MultiplayerManager::Instance().SyncGameState(
        m_pDevice,
        m_allOffset,
        m_carController->GetVelocityX(),
        m_carController->GetVelocityZ(),
        m_carController->GetSteer(),
        isOnRoad,
        isFinished,
        vLapToSend,
        parts
    );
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
        float speedMagnitude = std::sqrt(vx * vx + vz * vz);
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
    }

    m_cameraObject->Update();
    m_view = m_cameraComp->GetView();
    m_proj = m_cameraComp->GetProj();

#ifdef _DEBUG
    m_debugUIManager.Draw();
    if (m_gameUI) m_gameUI->DrawImGui();
#endif
}

// --------------------------------------------------------
// 描画の実装
// --------------------------------------------------------
void GameScene::Draw(ID3D11DeviceContext* context)
{
    // スカイドームの描画
    m_pSkyBox->Draw(context, m_view, m_proj);

    // 地面を描画
    m_stageManager.Draw(context, m_view, m_proj);

    for (auto& obj : m_gameObjects)
    {
        obj->Draw(context, m_view, m_proj);
    }

    // 他車の描画
    MultiplayerManager::Instance().Draw(context, m_view, m_proj);

    // 2D UIの描画
    SpriteManager::Instance().Begin();
    for (int i = 0; i < 3; ++i)
    {
        if (m_gameUI) m_gameUI->Draw();
    }

    // カウントダウンとゴールのアニメーション描画
    if (m_gameUI) 
    {
        // スタート時の描画
        m_gameUI->DrawCountdown(
            static_cast<int>(m_raceManager.GetState()),
            m_raceManager.GetCountdownTimer()
        );

        // ゴール時の描画
        if (m_raceManager.GetState() == RaceState::Finished)
        {
            m_gameUI->DrawGoal(m_raceManager.GetCountdownTimer());
        }
    }

    SpriteManager::Instance().End();
}