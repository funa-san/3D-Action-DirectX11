#include "LobbyScene.h"
#include "Input.h"
#include "SceneManager.h"
#include "GameScene.h"
#include "MultiplayerManager.h"
#include "SpriteManager.h"

LobbyScene::LobbyScene(TitleToLobbyData&& data)
{
    // std::move を使って、箱の中から安全に所有権を受け取る
    m_cameraObject = std::move(data.cameraObject);
    m_cameraComp = data.cameraComp;

    m_pSkyBox = std::move(data.skyBox);
    m_stageManager = std::move(data.stageManager);

    m_titleCar = std::move(data.titleCar);
    m_wheelFL = std::move(data.wheelFL);
    m_wheelFR = std::move(data.wheelFR);
    m_wheelRL = std::move(data.wheelRL);
    m_wheelRR = std::move(data.wheelRR);

    m_objectTransforms = data.objectTransforms;
    m_pTransCar = &m_objectTransforms["Car"];
    m_pTransFL = &m_objectTransforms["Wheel_FL"];
    m_pTransFR = &m_objectTransforms["Wheel_FR"];
    m_pTransRL = &m_objectTransforms["Wheel_RL"];
    m_pTransRR = &m_objectTransforms["Wheel_RR"];

    m_allOffset = data.allOffset;
    m_carRotation = data.carRotation;

    // 遷移直後の1フレーム目のチラつき防止
    if (m_cameraComp) 
    {
        m_view = m_cameraComp->GetView();
        m_proj = m_cameraComp->GetProj();
    }
}

void LobbyScene::Init(ID3D11Device* device)
{
    Input::Create();
    // 初期化時に渡されたデバイスを記憶しておく
    m_pDevice = device;

    // ネットワークを初期化
    MultiplayerManager::Instance().Init();

    // Ready状態をリセットしておく
    MultiplayerManager::Instance().ResetLobbyState();

    // UIの初期化をマネージャーに委譲
    m_uiManager = std::make_unique<LobbyUIManager>();
    m_uiManager->Init(device);

    m_state = LobbyState::ModeSelect; // 初期状態はモード選択
}

void LobbyScene::Update()
{
    Input::Update();

    if (m_waitTime > 0)
    {
        m_waitTime--;
    }

    // 3Dモデルの更新
    Update3DModels();

    // UIの更新
    if (m_uiManager)
    {
        m_uiManager->Update(m_state, MultiplayerManager::Instance().GetReadyMemberCount(), m_cursorIndex);
    }

    // 待機中なら以降のロジックは処理しない
    if (m_waitTime > 0) return;

    // 状態に応じた入力判定やネットワークのロジック処理
    ProcessStateLogic();
}

// --------------------------------------------------------
// 3Dモデルの更新処理
// --------------------------------------------------------
void LobbyScene::Update3DModels()
{
    if (m_stageManager) m_stageManager->Update();

    m_carRotation += 0.3f;
    if (m_carRotation > 360.0f) m_carRotation -= 360.0f;

    if (m_pTransCar) ApplyTransform(m_titleCar.get(), *m_pTransCar, m_carRotation);
    if (m_pTransFL)  ApplyTransform(m_wheelFL.get(), *m_pTransFL, m_carRotation);
    if (m_pTransFR)  ApplyTransform(m_wheelFR.get(), *m_pTransFR, m_carRotation);
    if (m_pTransRL)  ApplyTransform(m_wheelRL.get(), *m_pTransRL, m_carRotation);
    if (m_pTransRR)  ApplyTransform(m_wheelRR.get(), *m_pTransRR, m_carRotation);

    if (m_cameraObject) m_cameraObject->Update();
    if (m_titleCar) m_titleCar->Update();
    if (m_wheelFL) m_wheelFL->Update();
    if (m_wheelFR) m_wheelFR->Update();
    if (m_wheelRL) m_wheelRL->Update();
    if (m_wheelRR) m_wheelRR->Update();

    if (m_cameraComp) {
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
        m_cursorIndex = 0; // ソロモード
        m_stickMoved = true;
    }
    else if (downInput)
    {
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
        if (m_cursorIndex == 0) // ソロモード選択時
        {
            MultiplayerManager::Instance().SetOnlineMode(false);
            SceneManager::Instance().ChangeScene(new GameScene(), m_pDevice);
        }
        else // マルチモード選択時
        {
            // サーバー接続に成功した場合のみマルチ待機画面へ移行する
            if (MultiplayerManager::Instance().SetOnlineMode(true))
            {
                m_isReady = true;
                m_state = LobbyState::TransitionToMulti;
            }
            else
            {
                // 接続失敗時は画面を進めずコンソールにエラーを出す
                std::cout << "[Lobby Error] Failed to connect to server. Please start GameServer.exe first!" << std::endl;
            }
        }
    }
}

// マルチプレイ待機中のネットワークロジック
void LobbyScene::ProcessWaitingLogic()
{
    // アニメーション完了判定
    if (m_state == LobbyState::TransitionToMulti && m_uiManager->IsTransitionComplete())
    {
        m_state = LobbyState::WaitingForMatch;
    }

    // TCPでのパケット受信処理
    MultiplayerManager::Instance().UpdateLobby();

    if (m_state == LobbyState::WaitingForMatch)
    {
        // 連続入力を防ぐため、ボタンを離した瞬間に反応させる
        if (Input::GetKeyRelease(VK_RETURN) || Input::GetButtonRelease(XINPUT_A))
        {
            auto& netManager = MultiplayerManager::Instance();
            bool amIReady = netManager.IsPlayerReady(netManager.GetMyClientId());

            // 自分がホストの場合
            if (netManager.IsHost())
            {
                if (!amIReady)
                {
                    // 自分が未準備なら、まずは準備完了状態にする
                    netManager.SendReadySignal();
                }
                else
                {
                    // 自分が既に準備完了している場合
                    if (netManager.IsAllOthersReady())
                    {
                        // 他の全員も準備OKならゲームスタート
                        netManager.SendGameStartSignal();
                    }
                    else
                    {
                        // 誰かがまだなら、自分の準備状態をキャンセルして未準備に戻る
                        netManager.SendReadySignal();
                    }
                }
            }
            // 自分がクライアントの場合
            else
            {
                // クライアントは自分の状態を切り替えるだけ（スタート権限なし）
                netManager.SendReadySignal();
            }
        }
    }

    // ホストから開始合図を受け取った場合
    if (MultiplayerManager::Instance().IsGameStarted())
    {
        SceneManager::Instance().ChangeScene(new GameScene(), m_pDevice);
    }
}

void LobbyScene::Draw(ID3D11DeviceContext* context)
{
    // 背景と車を描画する
    if (m_pSkyBox) m_pSkyBox->Draw(context, m_view, m_proj);
    if (m_stageManager) m_stageManager->Draw(context, m_view, m_proj);

    if (m_titleCar) m_titleCar->Draw(context, m_view, m_proj);
    if (m_wheelFL)  m_wheelFL->Draw(context, m_view, m_proj);
    if (m_wheelFR)  m_wheelFR->Draw(context, m_view, m_proj);
    if (m_wheelRL)  m_wheelRL->Draw(context, m_view, m_proj);
    if (m_wheelRR)  m_wheelRR->Draw(context, m_view, m_proj);

    // UIとImGuiの描画
    if (m_uiManager)
    {
        auto& net = MultiplayerManager::Instance();
        m_uiManager->Draw(m_state);

        m_uiManager->DrawImGui(
            m_isReady,                               // モード選択が終わったか
            net.IsHost(),                            // 自分がホストか
            net.IsPlayerReady(net.GetMyClientId()),  // 自分が準備完了しているか
            net.GetReadyPlayerCount(),               // 部屋にいる合計人数
            net.GetReadyMemberCount(),               // 準備完了している人数
            net.GetTargetPlayerCount()               // 最大人数
        );
    }
}

void LobbyScene::ApplyTransform(GameObject* obj, const TransformData& local, float rotY)
{
    if (!obj) return;

    DirectX::XMMATRIX mLocal =
        DirectX::XMMatrixScaling(local.scale, local.scale, local.scale) *
        DirectX::XMMatrixRotationRollPitchYaw(
            DirectX::XMConvertToRadians(local.rotX),
            DirectX::XMConvertToRadians(local.rotY),
            DirectX::XMConvertToRadians(local.rotZ)) *
        DirectX::XMMatrixTranslation(local.posX, local.posY, local.posZ);

    DirectX::XMMATRIX mAll =
        DirectX::XMMatrixScaling(m_allOffset.scale, m_allOffset.scale, m_allOffset.scale) *
        DirectX::XMMatrixRotationRollPitchYaw(
            DirectX::XMConvertToRadians(m_allOffset.rotX),
            DirectX::XMConvertToRadians(m_allOffset.rotY + rotY),
            DirectX::XMConvertToRadians(m_allOffset.rotZ));

    DirectX::XMMATRIX finalWorld = mLocal * mAll;

    DirectX::XMVECTOR s, r, t;
    DirectX::XMMatrixDecompose(&s, &r, &t, finalWorld);

    DirectX::XMFLOAT3 fPos, fScale;
    DirectX::XMStoreFloat3(&fPos, t);
    DirectX::XMStoreFloat3(&fScale, s);

    obj->SetPos(fPos.x, fPos.y, fPos.z);
    obj->SetScale(fScale.x, fScale.y, fScale.z);

    obj->SetRot(DirectX::XMConvertToRadians(local.rotX + m_allOffset.rotX),
        DirectX::XMConvertToRadians(local.rotY + m_allOffset.rotY + rotY),
        DirectX::XMConvertToRadians(local.rotZ + m_allOffset.rotZ));
}