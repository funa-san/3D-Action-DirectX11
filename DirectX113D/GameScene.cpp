#include "GameScene.h"
#include "TimeManager.h"
#include "GameConfig.h"
#include "NetworkManager.h"
#include "NetworkClock.h"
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
#include "NetworkNoticeUI.h"
#include "MathUtility.h"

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

    // 車とカメラの生成後に行う
    m_raceFlow.Init(&m_raceManager, m_carController, m_cameraComp, &m_allOffset, m_pDevice);

    ParticleSystem::Instance().Clear();

    // 重い初期化がすべて終わってから伝える（サーバーは全員分そろうのを待ってGOの時刻を決める）
    MultiplayerManager::Instance().NotifyLoadComplete();
}

void GameScene::Update()
{
    Input::Update();

    const float dt = TimeManager::Instance().GetDeltaTime();

    // 順番に意味がある
    // ・通信を物理より先に回し、衝突判定で他車の最新の位置を使う
    // ・表示の補間は物理の後（今回のステップ結果を使う）
    UpdateRace(dt);
    UpdateNetwork();
    UpdatePhysics(dt);
    UpdateVisuals();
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
    auto skyComp = skyObject->AddComponent<SkyBoxComponent>();
    skyComp->InitSkyBox(m_pDevice, L"Asset/Texture/Sky.dds");

    // リストに登録すれば Update と Draw が自動で呼ばれる
    m_gameObjects.push_back(std::move(skyObject));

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

    // 補間の起点と表示用も同じ姿勢から始める（最初のフレームで車が飛ばないように）
    m_prevPhysicsOffset = m_allOffset;
    m_renderOffset = m_allOffset;

    // 車の生成（物理は m_allOffset を動かす）
    PlayerCarParts carParts = CarFactory::CreatePlayerCar(m_pDevice, m_gameObjects, m_objectTransforms, &m_allOffset);

    m_carController = carParts.controller;
    m_playerCarObject = carParts.body;

    // 毎フレームの文字列検索を避けるため、姿勢データのアドレスを控えておく
    m_pTransCar = carParts.bodyTransform;
    m_pTransFL = carParts.wheelFLTransform;
    m_pTransFR = carParts.wheelFRTransform;
    m_pTransRL = carParts.wheelRLTransform;
    m_pTransRR = carParts.wheelRRTransform;

    // ゲーム開始時の位置を「過去の座標」としてセットしておく
    m_carController->SetOldPos(startPos);
    m_carController->SetOldBumperPos(m_carController->GetFrontBumperPos());

    // 見た目は補間した表示用の姿勢で描く
    auto visualComp = carParts.body->AddComponent<CarVisualComponent>();
    visualComp->SetupVisuals(&m_renderOffset, m_carController);

    visualComp->AddTarget(CarPartType::Body, carParts.body, carParts.bodyTransform);
    visualComp->AddTarget(CarPartType::WheelFL, carParts.wheelFL, carParts.wheelFLTransform);
    visualComp->AddTarget(CarPartType::WheelFR, carParts.wheelFR, carParts.wheelFRTransform);
    visualComp->AddTarget(CarPartType::WheelRL, carParts.wheelRL, carParts.wheelRLTransform);
    visualComp->AddTarget(CarPartType::WheelRR, carParts.wheelRR, carParts.wheelRRTransform);

    // レースの判定は物理側の姿勢で行う
    m_raceManager.Init(&m_stageManager, m_carController, &m_allOffset);
}

void GameScene::InitCamera()
{
    m_cameraObject = std::make_unique<GameObject>();
    m_cameraComp = m_cameraObject->AddComponent<CameraComponent>();
    m_cameraComp->InitCamera(1280.0f, 720.0f);
    m_cameraComp->GetDistance() = m_cameraDistance;
    m_cameraComp->GetHeight() = m_cameraHeight;

    // カメラは見た目と同じ、補間した表示用の向きを追う（物理側を追うとカクつく）
    if (m_playerCarObject != nullptr)
    {
        m_cameraComp->SetFollowTarget(m_playerCarObject, &m_renderOffset.rotY, &m_pTransCar->rotY);
    }

    // JSONから読み込んだ値をカメラに反映
    m_cameraComp->GetEye() = m_cameraEye;
    m_cameraComp->GetTarget() = m_cameraTarget;
}

void GameScene::InitUI()
{
    m_gameUI = std::make_unique<GameSceneUI>();
    m_gameUI->Init(m_pDevice);

    // デバッグUIに監視対象を渡す
    m_debugUIManager.Init(m_pDevice, m_carController, m_cameraComp, &m_allOffset,
        &m_objectTransforms, m_savePath, &MultiplayerManager::Instance(), m_gameUI.get());

    Sound::Instance().Stop(SOUND_LABEL::TitleBGM);
}

// --------------------------------------------------------
// 更新
// --------------------------------------------------------
void GameScene::UpdateRace(float dt)
{
    if (!m_carController) return;

    m_raceManager.Update();
    m_stageManager.Update();
    m_raceFlow.Update(dt);
}

void GameScene::UpdateNetwork()
{
    if (!m_carController) return;

    // 車パーツの基準姿勢（他車モデルの生成に使う）
    CarPartsTransforms parts;
    parts.body = *m_pTransCar;
    parts.wheelFL = *m_pTransFL;
    parts.wheelFR = *m_pTransFR;
    parts.wheelRL = *m_pTransRL;
    parts.wheelRR = *m_pTransRR;

    // 自車の状態を1つにまとめてネットワーク層へ渡す（物理側の姿勢と、それを計算した時刻・操作）
    LocalCarSnapshot local;
    local.transform = m_allOffset;
    local.stateTimeMs = m_carController->GetPhysicsTimeMs();
    local.velX = m_carController->GetVelocityX();
    local.velZ = m_carController->GetVelocityZ();
    local.input = m_carController->GetCurrentInput();
    local.isOnRoad = m_raceManager.GetIsOnRoad();
    local.isFinished = m_carController->GetRaceData().IsFinished();
    local.raceProgress = m_carController->GetRaceProgress();

    MultiplayerManager::Instance().SyncGameState(m_pDevice, local, parts);
}

void GameScene::UpdatePhysics(float dt)
{
    if (!m_carController) return;

    const uint32_t frameNowMs = NetworkClock::NowMs();
    const int stepCount = m_fixedStep.Advance(dt);
    const auto& net = MultiplayerManager::Instance();

    for (int i = 0; i < stepCount; ++i)
    {
        // 補間の起点として、このステップの前の姿勢を残す
        m_prevPhysicsOffset = m_allOffset;

        const uint32_t stepTimeMs = m_fixedStep.GetStepTimeMs(frameNowMs, i, stepCount);
        m_carController->FixedUpdate(FixedStepTimer::STEP_SEC, stepTimeMs);

        // 衝突も同じ間隔で解決する（フレームレートで押し戻し量が変わらないように）
        if (net.IsOnlineMode())
        {
            NetworkCollisionManager::ResolveCollisions(
                *m_carController, m_allOffset, net.GetNetworkCars(), FixedStepTimer::STEP_SEC);
        }
    }
}

void GameScene::UpdateVisuals()
{
    // 物理は60Hz、描画はフレームごとなので、2つのステップの間を補間して表示する
    m_renderOffset = MathUtility::LerpTransform(m_prevPhysicsOffset, m_allOffset, m_fixedStep.GetAlpha());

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
        int speedKmH = std::clamp(static_cast<int>(calculatedSpeed), 0, static_cast<int>(MAX_SPEED_KMH));
        m_gameUI->UpdateSpeed(speedKmH);

        // ラップカウンター（最初の周が0の場合は1周目として表示する）
        auto& raceData = m_carController->GetRaceData();
        int currentLap = raceData.GetCurrentLap();
        if (currentLap == 0) currentLap = 1;
        m_gameUI->UpdateLap(currentLap);

        // 順位
        m_gameUI->UpdateRank(raceData.GetCurrentRank());

        // UIのテスト再生用タイマー
        m_gameUI->Update(TimeManager::Instance().GetDeltaTime());

        // ランキングUIのアニメーションタイマー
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
        // バック中は速度演出を出さない
        const float speed = m_carController->GetForwardDriveSpeed();
        pp->SetSpeed(speed / MAX_SPEED);
    }

#ifdef _DEBUG
    m_debugUIManager.Draw();
#endif
}

DirectX::XMFLOAT3 GameScene::GetPartWorldPos(const TransformData& localTransform) const
{
    // CarVisualComponent と同じ合成順・同じ表示用の姿勢にして、見えているタイヤ位置と一致させる
    const DirectX::XMMATRIX mLocal =
        DirectX::XMMatrixTranslation(localTransform.posX, localTransform.posY, localTransform.posZ);

    const DirectX::XMMATRIX mAll =
        DirectX::XMMatrixScaling(m_renderOffset.scale, m_renderOffset.scale, m_renderOffset.scale) *
        DirectX::XMMatrixRotationRollPitchYaw(
            DirectX::XMConvertToRadians(m_renderOffset.rotX),
            DirectX::XMConvertToRadians(m_renderOffset.rotY),
            DirectX::XMConvertToRadians(m_renderOffset.rotZ)) *
        DirectX::XMMatrixTranslation(m_renderOffset.posX, m_renderOffset.posY, m_renderOffset.posZ);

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
    const DirectX::XMFLOAT3 rearLeft = GetPartWorldPos(*m_pTransRL);
    const DirectX::XMFLOAT3 rearRight = GetPartWorldPos(*m_pTransRR);

    float sinYaw = 0.0f, cosYaw = 1.0f;
    DirectX::XMScalarSinCos(&sinYaw, &cosYaw, DirectX::XMConvertToRadians(m_renderOffset.rotY));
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
    for (auto& obj : m_gameObjects)
    {
        obj->Draw(context, m_view, m_proj);
    }

    // 地面
    m_stageManager.Draw(context, m_view, m_proj);

    // 他車
    MultiplayerManager::Instance().Draw(context, m_view, m_proj);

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

        // スピード・ラップ・順位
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

    // 自分の回線が切れた場合の通知
    if (m_raceFlow.IsConnectionLost())
    {
        const auto& net = MultiplayerManager::Instance();
        NetworkNoticeUI::Draw(
            NetworkNoticeUI::ToMessageText(net.GetConnectionState(), net.GetRejectReason()),
            "[Enter] / [A] でタイトルへ戻ります");
    }
}