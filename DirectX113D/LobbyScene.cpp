#include "LobbyScene.h"
#include "Input.h"
#include "SceneManager.h"
#include "GameScene.h"
#include "MultiplayerManager.h"
#include "SpriteManager.h"
#include "GameConfig.h"
#include "ModelFactory.h"
#include "SkyBoxComponent.h"
#include "ShowcaseCarComponent.h"
#include "Sound.h"
#include "TimeManager.h"
#include "LightingManager.h"
#include "NetworkNoticeUI.h"

#include <iostream>

LobbyScene::LobbyScene(TitleToLobbyData&& data)
{
    // std::move を使って、箱の中から安全に所有権を受け取る
    m_gameObjects = std::move(data.gameObjects);

    m_cameraObject = data.cameraObject;
    m_cameraComp = data.cameraComp;
    m_skyBoxObject = data.skyBoxObject;
    m_stageManager = std::move(data.stageManager);

    m_titleCar = data.titleCar;
    m_wheelFL = data.wheelFL;
    m_wheelFR = data.wheelFR;
    m_wheelRL = data.wheelRL;
    m_wheelRR = data.wheelRR;

    m_objectTransforms = data.objectTransforms;
    m_pTransCar = &m_objectTransforms["Car"];
    m_pTransFL = &m_objectTransforms["Wheel_FL"];
    m_pTransFR = &m_objectTransforms["Wheel_FR"];
    m_pTransRL = &m_objectTransforms["Wheel_RL"];
    m_pTransRR = &m_objectTransforms["Wheel_RR"];

    m_allOffset = data.allOffset;

    // 遷移直後の1フレーム目のチラつき防止
    if (m_cameraComp) 
    {
        m_view = m_cameraComp->GetView();
        m_proj = m_cameraComp->GetProj();
    }
}

void LobbyScene::Init(ID3D11Device* device)
{
    // 初期化時に渡されたデバイスを記憶しておく
    m_pDevice = device;

    // UIの初期化をマネージャーに委譲
    m_uiManager = std::make_unique<LobbyUIManager>();
    m_uiManager->Init(device);

    // GameSceneから来た場合自分で生成する
    if (m_gameObjects.empty())
    {
        SetupShowroom(device);
    }

    // マルチプレイの再戦かどうかで初期化を分ける
    if (MultiplayerManager::Instance().IsOnlineMode())
    {
        // 再戦時はネットワークを切断せず、待機画面からスタート
        m_isReady = true;
        m_state = LobbyState::WaitingForMatch;
        MultiplayerManager::Instance().ResetForRematch();

        // アニメーションをスキップして即座にUIを部屋に配置する
        m_uiManager->SetupRematchAnimation();
    }
    else
    {
        // 初回、またはソロ・切断からの戻り
        MultiplayerManager::Instance().LeaveOnline();
        MultiplayerManager::Instance().Init();
        m_state = LobbyState::ModeSelect;
    }

    if (m_titleCar)
    {
        // 車からコンポーネントを取得
        auto showcaseComp = m_titleCar->GetComponent<ShowcaseCarComponent>();
        if (showcaseComp)
        {
            // 元の速度に戻す
            showcaseComp->SetSpinSpeed(18.0f);
        }
    }

    // ロビーに戻ってきた時にBGMが鳴っていなければ再生
    if (!Sound::Instance().IsPlaying(SOUND_LABEL::TitleBGM))
    {
        Sound::Instance().Play(SOUND_LABEL::TitleBGM);
    }
}

void LobbyScene::Update()
{
    Input::Update();

    const float dt = TimeManager::Instance().GetDeltaTime();

    if (m_waitTime > 0.0f)
    {
        m_waitTime -= dt;
    }

    // 通知の表示時間を進める
    if (m_noticeTimer > 0.0f)
    {
        m_noticeTimer -= dt;
    }

    // 3Dモデルの更新
    Update3DModels();

    // UIの更新
    if (m_uiManager)
    {
        m_uiManager->Update(m_state, MultiplayerManager::Instance().GetReadyMemberCount(), m_cursorIndex);

        // 右側の設定パネルはここで描く（パネルの幅で、このフレームのゲーム画面の大きさが決まるため）
        auto& net = MultiplayerManager::Instance();
        m_uiManager->DrawImGui(
            m_isReady,                               // モード選択が終わったか
            net.IsHost(),                            // 自分がホストか
            net.IsPlayerReady(net.GetMyClientId()),  // 自分が準備完了しているか
            net.GetRoomMemberCount(),                // 部屋にいる合計人数
            net.GetReadyMemberCount(),               // 準備完了している人数
            net.GetTargetPlayerCount()               // 最大人数
        );
    }

    // 待機中なら以降のロジックは処理しない
    if (m_waitTime > 0.0f) return;

    // 状態に応じた入力判定やネットワークのロジック処理
    ProcessStateLogic();
}

// --------------------------------------------------------
// 3Dモデルの更新処理
// --------------------------------------------------------
void LobbyScene::Update3DModels()
{
    if (m_skyBoxObject) m_skyBoxObject->Update();
    if (m_stageManager) m_stageManager->Update();

    for (auto& obj : m_gameObjects)
    {
        obj->Update();
    }

    if (m_cameraComp) 
    {
        LightingManager::Instance().SetCameraPos(m_cameraComp->GetEye());
        m_view = m_cameraComp->GetView();
        m_proj = m_cameraComp->GetProj();
    }
}

// 状態に応じたロジックの振り分け
void LobbyScene::ProcessStateLogic()
{
    switch (m_state)
    {
    case LobbyState::ModeSelect:
        ProcessModeSelectLogic();
        break;

    case LobbyState::TransitionToMulti:
    case LobbyState::WaitingForMatch:
        ProcessWaitingLogic();
        break;
    }
}

// モード選択中の入力ロジック
void LobbyScene::ProcessModeSelectLogic()
{
    // 十字キー または 左スティックでカーソル移動
    float stickY = Input::GetLeftAnalogStick().y;
    bool upInput = Input::GetKeyTrigger(VK_UP) || Input::GetButtonTrigger(XINPUT_UP) || (stickY > 0.5f && !m_stickMoved);
    bool downInput = Input::GetKeyTrigger(VK_DOWN) || Input::GetButtonTrigger(XINPUT_DOWN) || (stickY < -0.5f && !m_stickMoved);

    if (upInput) 
    {
        if (m_cursorIndex != 0) Sound::Instance().Play(SOUND_LABEL::CursorSE);
        m_cursorIndex = 0; // ソロモード
        m_stickMoved = true;
    }
    else if (downInput)
    {
        if (m_cursorIndex != 1) Sound::Instance().Play(SOUND_LABEL::CursorSE);
        m_cursorIndex = 1; // マルチモード
        m_stickMoved = true;
    }

    if (std::abs(stickY) < 0.2f)
    {
        m_stickMoved = false; // スティックが戻ったら連続入力防止を解除
    }

    // Aボタン または Enterキー で決定
    if ((Input::GetKeyRelease(VK_RETURN) || Input::GetButtonRelease(XINPUT_A)) && !m_isReady)
    {
        // 決定のSE
        Sound::Instance().Play(SOUND_LABEL::DecisionSE);

        if (m_cursorIndex == 0) // ソロモード
        {
            MultiplayerManager::Instance().LeaveOnline();
            SceneManager::Instance().ChangeScene(std::make_unique<GameScene>(), m_pDevice);
        }
        else // マルチモード
        {
            // 接続できた場合のみ待機画面へ進む（入室の可否はこの後サーバーから届く）
            if (MultiplayerManager::Instance().StartOnline())
            {
                m_isReady = true;
                m_state = LobbyState::TransitionToMulti;
            }
            else
            {
                m_noticeText = NetworkNoticeUI::CONNECT_FAILED_TEXT;
                m_noticeTimer = NOTICE_DISPLAY_SEC;
                std::cout << "[Lobby Error] Failed to connect to server." << std::endl;
            }
        }
    }
}

// マルチプレイ待機中のネットワークロジック
void LobbyScene::ProcessWaitingLogic()
{
    auto& netManager = MultiplayerManager::Instance();

    // アニメーション完了判定
    if (m_state == LobbyState::TransitionToMulti && m_uiManager->IsTransitionComplete())
    {
        m_state = LobbyState::WaitingForMatch;
    }

    // TCPの受信と接続の確認
    netManager.UpdateLobby();

    // 入室を断られた・通信が切れた場合はモード選択へ戻す
    if (!netManager.IsOnlineMode())
    {
        ReturnToModeSelect();
        return;
    }

    if (m_state == LobbyState::WaitingForMatch)
    {
        const int roomCount = netManager.GetRoomMemberCount();
        const bool isEveryoneReady = (roomCount > 0) && (netManager.GetReadyMemberCount() == roomCount);

        // 準備 / キャンセルの切り替え
        if (Input::GetKeyRelease(VK_RETURN) || Input::GetButtonRelease(XINPUT_A))
        {
            const bool isReadyNow = netManager.IsPlayerReady(netManager.GetMyClientId());
            Sound::Instance().Play(isReadyNow ? SOUND_LABEL::CancelSE : SOUND_LABEL::ReadySE);

            netManager.SendReadySignal();
        }

        // 開始要求（ホストのみ）。実際に開始するかはサーバーが判定する
        if (netManager.IsHost() && isEveryoneReady)
        {
            const bool startPadPressed = (Input::GetLeftTrigger() > 0.5f) && (Input::GetRightTrigger() > 0.5f);
            const bool startKeyPressed = Input::GetKeyTrigger(VK_SPACE);

            if (startKeyPressed || startPadPressed)
            {
                netManager.SendGameStartSignal();
            }
        }
    }

    // サーバーから開始通知が届いた
    if (netManager.IsGameStarted())
    {
        SceneManager::Instance().ChangeScene(std::make_unique<GameScene>(), m_pDevice);
    }
}

void LobbyScene::ReturnToModeSelect()
{
    auto& netManager = MultiplayerManager::Instance();

    // 状態を捨てる前に理由を控えておく
    m_noticeText = NetworkNoticeUI::ToMessageText(netManager.GetConnectionState(), netManager.GetRejectReason());
    m_noticeTimer = NOTICE_DISPLAY_SEC;

    netManager.LeaveOnline();

    m_isReady = false;
    m_state = LobbyState::ModeSelect;

    // 直後の決定ボタンの誤入力を防ぐ
    m_waitTime = 0.5f;

    Sound::Instance().Play(SOUND_LABEL::CancelSE);
}

void LobbyScene::SetupShowroom(ID3D11Device* device)
{
    // カメラの生成と設定（JSONから綺麗に読み込む！）
    auto cameraObj = std::make_unique<GameObject>();
    m_cameraComp = cameraObj->AddComponent<CameraComponent>();
    m_cameraComp->InitCamera(1280.0f, 720.0f);

    DirectX::XMFLOAT3 camEye = { 57.0f, 200.0f, -600.0f };
    DirectX::XMFLOAT3 camTarget = { -157.0f, 22.0f, -94.0f };
    GameConfig::LoadTitleConfig("Asset/Config/title_config.json", camEye, camTarget);

    m_cameraComp->GetEye() = camEye;
    m_cameraComp->GetTarget() = camTarget;
    m_cameraComp->UpdateForEditor(camEye, camTarget);

    m_cameraObject = cameraObj.get();
    m_gameObjects.push_back(std::move(cameraObj));

    // スカイボックス
    auto skyBoxObj = std::make_unique<GameObject>();
    skyBoxObj->AddComponent<SkyBoxComponent>()->InitSkyBox(device, L"Asset/Texture/Sky.dds");
    m_skyBoxObject = skyBoxObj.get();
    m_gameObjects.push_back(std::move(skyBoxObj));

    // マップ
    m_stageManager = std::make_unique<StageManager>();
    m_stageManager->Init(device, "Asset/Config/map.json");
    ModelFactory::Instance().GetType(device, "#Plane");

    // 車とコンポーネントの生成
    DirectX::XMFLOAT3 dummyEye, dummyTarget; float dummyDist, dummyHeight;
    GameConfig::LoadTransformConfig("Asset/Config/transform.json", dummyEye, dummyTarget, dummyDist, dummyHeight, m_allOffset, m_objectTransforms);

    ModelType* carModel = ModelFactory::Instance().GetType(device, "Asset/Model/Carbody.mymesh");
    ModelType* wheelModel = ModelFactory::Instance().GetType(device, "Asset/Model/wheel.mymesh");

    auto titleCar = std::make_unique<GameObject>(carModel);
    m_titleCar = titleCar.get();
    auto showcaseComp = m_titleCar->AddComponent<ShowcaseCarComponent>();
    showcaseComp->Setup(m_allOffset);
    showcaseComp->AddPart(m_titleCar, m_objectTransforms["Car"]);
    m_gameObjects.push_back(std::move(titleCar));

    auto wheelFL = std::make_unique<GameObject>(wheelModel);
    m_wheelFL = wheelFL.get();
    showcaseComp->AddPart(m_wheelFL, m_objectTransforms["Wheel_FL"]);
    m_gameObjects.push_back(std::move(wheelFL));

    auto wheelFR = std::make_unique<GameObject>(wheelModel);
    m_wheelFR = wheelFR.get();
    showcaseComp->AddPart(m_wheelFR, m_objectTransforms["Wheel_FR"]);
    m_gameObjects.push_back(std::move(wheelFR));

    auto wheelRL = std::make_unique<GameObject>(wheelModel);
    m_wheelRL = wheelRL.get();
    showcaseComp->AddPart(m_wheelRL, m_objectTransforms["Wheel_RL"]);
    m_gameObjects.push_back(std::move(wheelRL));

    auto wheelRR = std::make_unique<GameObject>(wheelModel);
    m_wheelRR = wheelRR.get();
    showcaseComp->AddPart(m_wheelRR, m_objectTransforms["Wheel_RR"]);
    m_gameObjects.push_back(std::move(wheelRR));
}

void LobbyScene::Draw(ID3D11DeviceContext* context)
{
    // 背景と車を描画する
    for (auto& obj : m_gameObjects)
    {
        obj->Draw(context, m_view, m_proj);
    }
    if (m_stageManager) m_stageManager->Draw(context, m_view, m_proj);
}

void LobbyScene::DrawUI(ID3D11DeviceContext* context)
{
    if (!m_uiManager) return;

    m_uiManager->Draw(m_state);

    if (m_noticeTimer > 0.0f && m_noticeText != nullptr)
    {
        NetworkNoticeUI::Draw(m_noticeText, nullptr);
    }
}