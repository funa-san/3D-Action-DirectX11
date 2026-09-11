#include "RaceFlowController.h"

#include "CarController.h"
#include "CameraComponent.h"
#include "TransformData.h"
#include "ICarInput.h"
#include "Input.h"
#include "Sound.h"
#include "MultiplayerManager.h"
#include "SceneManager.h"
#include "TitleScene.h"
#include "LobbyScene.h"
#include "GameScene.h"

#include <cmath>
#include <iostream>

void RaceFlowController::Init(RaceManager* raceManager,
    std::shared_ptr<CarController> carController,
    std::shared_ptr<CameraComponent> cameraComp,
    const TransformData* allOffset,
    ID3D11Device* device)
{
    m_pRaceManager = raceManager;
    m_carController = carController;
    m_cameraComp = cameraComp;
    m_pAllOffset = allOffset;
    m_pDevice = device;
}

void RaceFlowController::Update(float dt)
{
    if (!m_pRaceManager || !m_carController) return;

    // 分岐前の状態を控えておく（switch内で遷移しても共通処理は元の状態で判定する）
    const RaceState currentState = m_pRaceManager->GetState();

    switch (currentState)
    {
    case RaceState::WaitSync:     ProcessWaitSyncState(dt);     break;
    case RaceState::Countdown:    ProcessCountdownState(dt);    break;
    case RaceState::Go:           ProcessGoState(dt);           break;
    case RaceState::Ranking:      ProcessRankingState();        break;
    case RaceState::ResultSelect: ProcessResultSelectState();   break;
    default: break;
    }

    // 完走判定などの共通ロジック
    ProcessRaceTransitionLogic(currentState);

    // 自分のローカルGOALタイマーを進める
    if (m_localGoalTimer > 0.0f)
    {
        m_localGoalTimer -= dt;
    }
}

void RaceFlowController::ProcessWaitSyncState(float dt)
{
    // 自分の操作をロック
    m_carController->SetControlEnabled(false);

    // 車の真正面からスタートし後ろへ回り込む演出
    if (m_isFirstFrame)
    {
        float carYawRad = DirectX::XMConvertToRadians(m_pAllOffset->rotY);
        // 真正面だと左右のどちらに回るかブレるため、約170度からスタートする
        m_cameraComp->SetCurrentYaw(carYawRad + 3.0f);
        m_cameraComp->SnapToTarget();
        m_cameraComp->SetCinematicMode(true);
        m_isFirstFrame = false;
    }

    float timer = m_pRaceManager->GetCountdownTimer() - dt;
    m_pRaceManager->SetCountdownTimer(timer);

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
        m_pRaceManager->SetCountdownTimer(2.99f);
        m_pRaceManager->SetState(RaceState::Countdown);

        // カウントダウン開始の３の音を鳴らす
        Sound::Instance().Play(SOUND_LABEL::CountdownSE);
    }
}

void RaceFlowController::ProcessCountdownState(float dt)
{
    float oldTimer = m_pRaceManager->GetCountdownTimer();
    float timer = oldTimer - dt;
    m_pRaceManager->SetCountdownTimer(timer);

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
        m_pRaceManager->SetState(RaceState::Go);
        m_carController->SetControlEnabled(true);

        // GO!!の音を鳴らす
        Sound::Instance().Play(SOUND_LABEL::GoSE);

        // カウントダウンが終わった瞬間にゲームBGMスタート
        Sound::Instance().Play(SOUND_LABEL::GameBGM);
    }
}

void RaceFlowController::ProcessGoState(float dt)
{
    float timer = m_pRaceManager->GetCountdownTimer() - dt;
    m_pRaceManager->SetCountdownTimer(timer);

    if (timer <= -1.0f)
    {
        m_pRaceManager->SetState(RaceState::Racing);
    }
}

void RaceFlowController::ProcessRankingState()
{
    if (Input::GetKeyTrigger(VK_RETURN) || Input::GetButtonTrigger(XINPUT_A))
    {
        m_pRaceManager->SetState(RaceState::ResultSelect);
    }
}

void RaceFlowController::ProcessResultSelectState()
{
    // カーソル移動
    float stickY = Input::GetLeftAnalogStick().y;
    bool upInput = Input::GetKeyTrigger(VK_UP) || Input::GetButtonTrigger(XINPUT_UP) || (stickY > 0.5f && !m_stickMoved);
    bool downInput = Input::GetKeyTrigger(VK_DOWN) || Input::GetButtonTrigger(XINPUT_DOWN) || (stickY < -0.5f && !m_stickMoved);

    if (upInput)
    {
        Sound::Instance().Play(SOUND_LABEL::CursorSE);
        m_resultCursorIndex--;
        if (m_resultCursorIndex < 0) m_resultCursorIndex = 2;
        m_stickMoved = true;
    }
    else if (downInput)
    {
        Sound::Instance().Play(SOUND_LABEL::CursorSE);
        m_resultCursorIndex++;
        if (m_resultCursorIndex > 2) m_resultCursorIndex = 0;
        m_stickMoved = true;
    }

    if (std::abs(stickY) < 0.2f) m_stickMoved = false;

    // シーン遷移処理
    if (Input::GetKeyTrigger(VK_RETURN) || Input::GetButtonTrigger(XINPUT_A))
    {
        Sound::Instance().Play(SOUND_LABEL::DecisionSE);
        Sound::Instance().Stop(SOUND_LABEL::AcceleratorSE);
        Sound::Instance().Stop(SOUND_LABEL::CurveSE);
        Sound::Instance().Stop(SOUND_LABEL::GameBGM);

        if (m_resultCursorIndex == 0)
        {
            MultiplayerManager::Instance().Release();
            MultiplayerManager::Instance().SetOnlineMode(false);
            MultiplayerManager::Instance().ResetLobbyState();
            SceneManager::Instance().ChangeScene(std::make_unique<TitleScene>(), m_pDevice);
        }
        else if (m_resultCursorIndex == 1)
        {
            MultiplayerManager::Instance().Release();
            MultiplayerManager::Instance().SetOnlineMode(false);
            MultiplayerManager::Instance().ResetLobbyState();
            SceneManager::Instance().ChangeScene(std::make_unique<LobbyScene>(), m_pDevice);
        }
        else if (m_resultCursorIndex == 2)
        {
            if (MultiplayerManager::Instance().IsOnlineMode())
            {
                // マルチプレイ再戦
                SceneManager::Instance().ChangeScene(std::make_unique<LobbyScene>(), m_pDevice);
            }
            else
            {
                // ソロモード再戦
                SceneManager::Instance().ChangeScene(std::make_unique<GameScene>(), m_pDevice);
            }
        }
    }
}

void RaceFlowController::ProcessRaceTransitionLogic(RaceState currentState)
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