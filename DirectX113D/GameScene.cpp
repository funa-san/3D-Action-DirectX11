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
    // シーンを抜けるときに振動を持ち越さない
    Input::StopVibration();

    // アプリが消える直前に現在の値を保存する
    GameConfig::SaveTransformConfig(m_savePath, m_cameraComp, m_allOffset, m_objectTransforms);
}

void GameScene::Init(ID3D11Device* device)
{
    m_pDevice = device;
    TimeManager::Instance().Init();

    // 役割ごとに初期化を呼び出す
    InitStage();
    InitPlayer();
    InitCamera();
    InitUI();
    // レース進行の制御を初期化する（車とカメラの生成後に行う必要がある）
    m_raceFlow.Init(&m_raceManager, m_carController, m_cameraComp, &m_allOffset, m_pDevice);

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

    // 車の生成（各パーツへの参照をまとめて受け取る）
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

    // 車の見た目を管理するコンポーネント
    auto visualComp = carParts.body->AddComponent<CarVisualComponent>();
    visualComp->SetupVisuals(&m_allOffset, m_carController);

    // 生成済みのパーツを名前で登録する
    visualComp->AddTarget(CarPartType::Body, carParts.body, carParts.bodyTransform);
    visualComp->AddTarget(CarPartType::WheelFL, carParts.wheelFL, carParts.wheelFLTransform);
    visualComp->AddTarget(CarPartType::WheelFR, carParts.wheelFR, carParts.wheelFRTransform);
    visualComp->AddTarget(CarPartType::WheelRL, carParts.wheelRL, carParts.wheelRLTransform);
    visualComp->AddTarget(CarPartType::WheelRR, carParts.wheelRR, carParts.wheelRRTransform);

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
        m_cameraComp->SetFollowTarget(m_playerCarObject, &m_allOffset.rotY, &m_pTransCar->rotY);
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

    // 現在のステートに応じたレース進行の制御
    m_raceFlow.Update(dt);

    // 自車の物理挙動・入力処理の更新
    m_carController->Update(dt);
    for (auto& obj : m_gameObjects) obj->Update();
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
    parts.body = *m_pTransCar;
    parts.wheelFL = *m_pTransFL;
    parts.wheelFR = *m_pTransFR;
    parts.wheelRL = *m_pTransRL;
    parts.wheelRR = *m_pTransRR;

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
    if (m_gameUI) m_gameUIEditor.Draw(*m_gameUI);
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
        const TransformData& wheel = m_smokeEmitLeft ? *m_pTransRL : *m_pTransRR;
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

    m_gameUI->Draw(static_cast<int>(m_raceManager.GetState()));

    // カウントダウンとゴールとランキングのアニメーション描画
    if (m_gameUI)
    {
        // スタート時の描画
        m_gameUI->DrawCountdown(
            static_cast<int>(m_raceManager.GetState()),
            m_raceManager.GetCountdownTimer()
        );

        // ゴール時の描画
        const float goalTimer = m_raceFlow.GetGoalAnimTimer();
        if (goalTimer > 0.0f)
        {
            m_gameUI->DrawGoal(goalTimer);
        }

        if (m_raceManager.GetState() == RaceState::Ranking)
        {
            m_gameUI->DrawRanking(m_raceManager.GetFinalRanking(), m_raceManager.GetFinalTimes());
        }
        else if (m_raceManager.GetState() == RaceState::ResultSelect)
        {
            m_gameUI->DrawResultSelect(m_raceFlow.GetResultCursorIndex());
        }
    }

    SpriteManager::Instance().End();
}