#include "LobbyScene.h"
#include "IInputDevice.h"
#include "SceneManager.h"
#include "GameScene.h"
#include "ILobbyNetwork.h"
#include "ServerConnection.h"
#include "SpriteManager.h"
#include "GameConfig.h"
#include "ModelFactory.h"
#include "SkyBoxComponent.h"
#include "CarFactory.h"
#include "CarPhysics.h"
#include "TurntableComponent.h"
#include "ISoundPlayer.h"
#include "TimeManager.h"
#include "LightingManager.h"
#include "NetworkNoticeUI.h"
#include "RoomListUI.h"

#include <algorithm>
#include <cmath>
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

    m_objectTransforms = data.objectTransforms;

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
    m_uiManager->Init(device, LobbyNetwork(), SoundPlayer());

    // GameSceneから来た場合自分で生成する
    if (m_gameObjects.empty())
    {
        SetupShowroom(device);
    }

    // マルチプレイの再戦かどうかで初期化を分ける
    if (LobbyNetwork().IsOnlineMode())
    {
        // 再戦時はネットワークを切断せず、待機画面からスタート
        m_isReady = true;
        m_state = LobbyState::WaitingForMatch;
        LobbyNetwork().ResetForRematch();

        // アニメーションをスキップして即座にUIを部屋に配置する
        m_uiManager->SetupRematchAnimation();
    }
    else
    {
        // 初回、またはソロ・切断からの戻り
        LobbyNetwork().LeaveOnline();
        LobbyNetwork().Init();
        m_state = LobbyState::ModeSelect;
    }

    if (m_titleCar)
    {
        // 車からコンポーネントを取得
        auto showcaseComp = m_titleCar->GetComponent<TurntableComponent>();
        if (showcaseComp)
        {
            // 元の速度に戻す
            showcaseComp->SetSpinSpeed(TurntableComponent::DEFAULT_SPIN_SPEED);
        }
    }

    // ロビーに戻ってきた時にBGMが鳴っていなければ再生
    if (!SoundPlayer().IsPlaying(SOUND_LABEL::TitleBGM))
    {
        SoundPlayer().Play(SOUND_LABEL::TitleBGM);
    }
}

void LobbyScene::Update()
{
    InputDevice().Update();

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
        m_uiManager->Update(m_state, LobbyNetwork().GetReadyMemberCount(), m_cursorIndex);

        // 右側の設定パネルはここで描く（パネルの幅で、このフレームのゲーム画面の大きさが決まるため）
        ILobbyNetwork& net = LobbyNetwork();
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

    case LobbyState::RoomSelect:
        ProcessRoomSelectLogic();
        break;
    }
}

int LobbyScene::ReadVerticalInput()
{
    // 十字キー または 左スティック（倒しっぱなしでは1回だけ）
    const float stickY = InputDevice().GetLeftAnalogStick().y;
    const bool upInput = InputDevice().GetKeyTrigger(VK_UP) || InputDevice().GetButtonTrigger(XINPUT_UP) || (stickY > 0.5f && !m_stickMoved);
    const bool downInput = InputDevice().GetKeyTrigger(VK_DOWN) || InputDevice().GetButtonTrigger(XINPUT_DOWN) || (stickY < -0.5f && !m_stickMoved);

    if (std::abs(stickY) < 0.2f) m_stickMoved = false; // スティックが戻ったら連続入力防止を解除
    if (std::abs(stickY) > 0.5f) m_stickMoved = true;

    if (upInput) return -1;
    if (downInput) return 1;
    return 0;
}

bool LobbyScene::IsBackPressed() const
{
    return InputDevice().GetKeyTrigger(VK_ESCAPE) || InputDevice().GetButtonTrigger(XINPUT_B);
}

// 部屋の一覧で選んでいる時のロジック
void LobbyScene::ProcessRoomSelectLogic()
{
    ILobbyNetwork& netManager = LobbyNetwork();

    // TCPの受信と接続の確認（一覧はサーバーから変わるたびに届く）
    netManager.UpdateLobby();

    // 入室を断られた・通信が切れた場合はモード選択へ戻す
    if (!netManager.IsOnlineMode())
    {
        ReturnToModeSelect();
        return;
    }

    // 部屋に入れた（部屋の人の帯がスライドしてくる）
    if (netManager.IsInRoom())
    {
        m_state = LobbyState::WaitingForMatch;
        return;
    }

    // 入れなかった理由を出す（サーバーからは切断されないので、そのまま選び直せる）
    if (const std::optional<JoinRejectReason> rejection = netManager.TakeRoomEnterRejection())
    {
        m_noticeText = NetworkNoticeUI::ToMessageText(ConnectionState::Rejected, *rejection);
        m_noticeTimer = NOTICE_DISPLAY_SEC;
        SoundPlayer().Play(SOUND_LABEL::CancelSE);
    }

    // 返事を待っている間は操作を受け付けない（二重に頼まないため）
    if (netManager.IsEnteringRoom()) return;

    // モード選択へ戻る（サーバーからも抜ける）
    if (IsBackPressed())
    {
        SoundPlayer().Play(SOUND_LABEL::CancelSE);
        netManager.LeaveOnline();
        m_isReady = false;
        m_state = LobbyState::ModeSelect;
        m_waitTime = 0.5f; // 直後の決定ボタンの誤入力を防ぐ
        return;
    }

    // 上下で行を選ぶ（端で止める）
    const int move = ReadVerticalInput();
    if (move != 0)
    {
        const int next = std::clamp(m_roomCursor + move, 0, RoomListUI::ROW_COUNT - 1);
        if (next != m_roomCursor) SoundPlayer().Play(SOUND_LABEL::CursorSE);
        m_roomCursor = next;
    }

    // 決定。一覧がまだ届いていなければ選ばせない
    const auto& rooms = netManager.GetRoomSummaries();
    if (rooms && (InputDevice().GetKeyRelease(VK_RETURN) || InputDevice().GetButtonRelease(XINPUT_A)))
    {
        const uint8_t roomId = RoomListUI::ToRoomId(m_roomCursor);

        // 入れないと分かっている部屋には頼まない（最後に決めるのはサーバー。ここをすり抜けても、サーバーが理由を返す）
        if (roomId != NO_ROOM && !RoomListUI::CanEnter((*rooms)[roomId]))
        {
            SoundPlayer().Play(SOUND_LABEL::CancelSE);
            return;
        }

        SoundPlayer().Play(SOUND_LABEL::DecisionSE);
        netManager.EnterRoom(roomId);
    }
}

// モード選択中の入力ロジック
void LobbyScene::ProcessModeSelectLogic()
{
    // 十字キー または 左スティックでカーソル移動
    float stickY = InputDevice().GetLeftAnalogStick().y;
    bool upInput = InputDevice().GetKeyTrigger(VK_UP) || InputDevice().GetButtonTrigger(XINPUT_UP) || (stickY > 0.5f && !m_stickMoved);
    bool downInput = InputDevice().GetKeyTrigger(VK_DOWN) || InputDevice().GetButtonTrigger(XINPUT_DOWN) || (stickY < -0.5f && !m_stickMoved);

    if (upInput) 
    {
        if (m_cursorIndex != 0) SoundPlayer().Play(SOUND_LABEL::CursorSE);
        m_cursorIndex = 0; // ソロモード
        m_stickMoved = true;
    }
    else if (downInput)
    {
        if (m_cursorIndex != 1) SoundPlayer().Play(SOUND_LABEL::CursorSE);
        m_cursorIndex = 1; // マルチモード
        m_stickMoved = true;
    }

    if (std::abs(stickY) < 0.2f)
    {
        m_stickMoved = false; // スティックが戻ったら連続入力防止を解除
    }

    // Aボタン または Enterキー で決定
    if ((InputDevice().GetKeyRelease(VK_RETURN) || InputDevice().GetButtonRelease(XINPUT_A)) && !m_isReady)
    {
        // 決定のSE
        SoundPlayer().Play(SOUND_LABEL::DecisionSE);

        if (m_cursorIndex == 0) // ソロモード
        {
            LobbyNetwork().LeaveOnline();
            SceneManager::Instance().ChangeScene(std::make_unique<GameScene>(), m_pDevice);
        }
        else // マルチモード
        {
            // レースで使うのと同じファイルから車の性能を読み、そのハッシュを入室の時に送る
            // （他車の外挿は全員が同じ性能で走る前提なので、違う人はサーバーが部屋に入れない）
            CarPhysicsParams carParams;
            CarPhysics::LoadParams(CarPhysics::CONFIG_PATH, carParams);

            // 接続できた場合のみ待機画面へ進む（入室の可否はこの後サーバーから届く）
            if (LobbyNetwork().StartOnline(CarPhysics::HashParams(carParams)))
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
    ILobbyNetwork& netManager = LobbyNetwork();

    // ロゴが退場し終わったら、部屋の一覧を出す
    if (m_state == LobbyState::TransitionToMulti && m_uiManager->IsTransitionComplete())
    {
        m_state = LobbyState::RoomSelect;
        m_roomCursor = RoomListUI::AUTO_ROW;
        return;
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
        // 部屋を出て一覧に戻る（レースが始まった後は出られない）
        if (IsBackPressed() && !netManager.IsGameStarted())
        {
            SoundPlayer().Play(SOUND_LABEL::CancelSE);
            netManager.LeaveRoom();
            m_state = LobbyState::RoomSelect;
            return;
        }

        const int roomCount = netManager.GetRoomMemberCount();
        const bool isEveryoneReady = (roomCount > 0) && (netManager.GetReadyMemberCount() == roomCount);

        // 準備 / キャンセルの切り替え
        if (InputDevice().GetKeyRelease(VK_RETURN) || InputDevice().GetButtonRelease(XINPUT_A))
        {
            const bool isReadyNow = netManager.IsPlayerReady(netManager.GetMyClientId());
            SoundPlayer().Play(isReadyNow ? SOUND_LABEL::CancelSE : SOUND_LABEL::ReadySE);

            netManager.SendReadySignal();
        }

        // 開始要求（ホストのみ）。実際に開始するかはサーバーが判定する
        if (netManager.IsHost() && isEveryoneReady)
        {
            const bool startPadPressed = (InputDevice().GetLeftTrigger() > 0.5f) && (InputDevice().GetRightTrigger() > 0.5f);
            const bool startKeyPressed = InputDevice().GetKeyTrigger(VK_SPACE);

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
    ILobbyNetwork& netManager = LobbyNetwork();

    // 状態を捨てる前に理由を控えておく
    m_noticeText = NetworkNoticeUI::ToMessageText(netManager.GetConnectionState(), netManager.GetRejectReason());
    m_noticeTimer = NOTICE_DISPLAY_SEC;

    netManager.LeaveOnline();

    m_isReady = false;
    m_state = LobbyState::ModeSelect;

    // 直後の決定ボタンの誤入力を防ぐ
    m_waitTime = 0.5f;

    SoundPlayer().Play(SOUND_LABEL::CancelSE);
}

void LobbyScene::SetupShowroom(ID3D11Device* device)
{
    // カメラの生成と設定（JSONから綺麗に読み込む！）
    auto cameraObj = std::make_unique<GameObject>();
    m_cameraComp = cameraObj->AddComponent<CameraComponent>(1280.0f, 720.0f);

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
    skyBoxObj->AddComponent<SkyBoxComponent>(device);
    m_skyBoxObject = skyBoxObj.get();
    m_gameObjects.push_back(std::move(skyBoxObj));

    // マップ
    m_stageManager = std::make_unique<StageManager>();
    m_stageManager->Init(device, "Asset/Config/map.json");
    ModelFactory::Instance().GetType(device, "#Plane");

    // 車とコンポーネントの生成
    DirectX::XMFLOAT3 dummyEye, dummyTarget; float dummyDist, dummyHeight;
    GameConfig::LoadTransformConfig("Asset/Config/transform.json", dummyEye, dummyTarget, dummyDist, dummyHeight, m_allOffset, m_objectTransforms);

    // 展示の車（1台 = 1つの GameObject。組み立ては CarFactory に任せる）
    auto titleCar = CarFactory::CreateShowroomCar(device, m_allOffset, m_objectTransforms);
    m_titleCar = titleCar.get();
    m_gameObjects.push_back(std::move(titleCar));
}

void LobbyScene::Draw(ID3D11DeviceContext* context)
{
    // 地面を先に描く
    if (m_stageManager) m_stageManager->Draw(context, m_view, m_proj);

    // 空と車を描画する
    for (auto& obj : m_gameObjects)
    {
        obj->Draw(context, m_view, m_proj);
    }
}

void LobbyScene::DrawUI(ID3D11DeviceContext* context)
{
    if (!m_uiManager) return;

    m_uiManager->Draw(m_state);

    if (m_state == LobbyState::RoomSelect)
    {
        const ILobbyNetwork& net = LobbyNetwork();
        m_uiManager->DrawRoomList(net.GetRoomSummaries(), m_roomCursor, net.IsEnteringRoom());
    }

    if (m_noticeTimer > 0.0f && m_noticeText != nullptr)
    {
        NetworkNoticeUI::Draw(m_noticeText, nullptr);
    }
}