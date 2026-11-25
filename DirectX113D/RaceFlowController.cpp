#include "RaceFlowController.h"

#include "CarController.h"
#include "CameraComponent.h"
#include "TransformData.h"
#include "ICarInput.h"
#include "IInputDevice.h"
#include "ISoundPlayer.h"
#include "IRaceNetwork.h"
#include "ServerConnection.h"
#include "NetworkClock.h"
#include "SceneManager.h"
#include "TitleScene.h"
#include "LobbyScene.h"
#include "GameScene.h"

#include <algorithm>
#include <cmath>

void RaceFlowController::Init(RaceManager* raceManager,
    CarController* carController,
    CameraComponent* cameraComp,
    const TransformData* allOffset,
    IRaceNetwork* network,
    ISoundPlayer* sound,
    const IInputDevice* input,
    ID3D11Device* device)
{
    m_pRaceManager = raceManager;
    m_network = network;
    m_sound = sound;
    m_input = input;
    m_carController = carController;
    m_cameraComp = cameraComp;
    m_pAllOffset = allOffset;
    m_pDevice = device;
}

void RaceFlowController::Update(float dt)
{
    if (!m_pRaceManager || !m_carController || !m_network || !m_sound || !m_input) return;

    // 回線が切れたらレースを続けず、通知を出してタイトルへ戻す
    if (IsConnectionLost())
    {
        ProcessConnectionLostState();
        return;
    }

    // 分岐前の状態で共通処理を判定する
    const RaceState currentState = m_pRaceManager->GetState();

    switch (currentState)
    {
    case RaceState::WaitSync:
    case RaceState::Countdown:
    case RaceState::Go:           ProcessStartSequence();     break;
    case RaceState::Ranking:      ProcessRankingState();      break;
    case RaceState::ResultSelect: ProcessResultSelectState(); break;
    default: break;
    }

    ProcessRaceTransitionLogic(currentState);

    if (m_localGoalTimer > 0.0f)
    {
        m_localGoalTimer -= dt;
    }
}

void RaceFlowController::ProcessStartSequence()
{
    PlayIntroCameraOnce();

    const RaceState current = m_pRaceManager->GetState();
    if (current == RaceState::WaitSync)
    {
        m_carController->SetControlEnabled(false);
    }

    if (!TryResolveGoTime()) return;

    // 残り時間は時計の差で求める（処理落ちしても、他の人と同じ瞬間にGOになる）
    const int32_t remainingMs = static_cast<int32_t>(m_goLocalMs - NetworkClock::NowMs());
    const float secondsUntilGo = static_cast<float>(remainingMs) / 1000.0f;

    // UIは Countdown で 2.99→0、Go で 0→-1 のタイマーを想定している
    const float timer = std::min(secondsUntilGo, COUNTDOWN_SEC - 0.01f);

    const RaceState next = ToStartPhase(secondsUntilGo);
    if (next != current)
    {
        EnterStartPhase(current, next);
    }
    else if (current == RaceState::Countdown)
    {
        // 秒が切り替わった瞬間に 2, 1 の音を鳴らす
        if (static_cast<int>(m_pRaceManager->GetCountdownTimer()) != static_cast<int>(timer))
        {
            m_sound->Play(SOUND_LABEL::CountdownSE);
        }
    }

    m_pRaceManager->SetCountdownTimer(timer);
}

void RaceFlowController::PlayIntroCameraOnce()
{
    if (!m_isFirstFrame) return;
    m_isFirstFrame = false;

    // 真正面だと回り込む向きがブレるため、約170度ずらして始める
    const float carYawRad = DirectX::XMConvertToRadians(m_pAllOffset->rotY);
    m_cameraComp->SetCurrentYaw(carYawRad + 3.0f);
    m_cameraComp->SnapToTarget();
    m_cameraComp->SetCinematicMode(true);
}

bool RaceFlowController::TryResolveGoTime()
{
    if (m_hasGoTime) return true;

    const IRaceNetwork& net = *m_network;
    if (net.IsOnlineMode())
    {
        // 全員の読み込みが終わると、サーバーからGOの時刻が届く
        const std::optional<uint32_t> goLocalMs = net.GetGoLocalTime();
        if (!goLocalMs) return false;

        m_goLocalMs = *goLocalMs;
    }
    else
    {
        m_goLocalMs = NetworkClock::NowMs() + OFFLINE_START_DELAY_MS;
    }

    m_hasGoTime = true;

    // レースタイムもGOの時刻から数える
    m_pRaceManager->SetRaceStartTime(m_goLocalMs);

    // 操作も、GOの時刻から始まる物理のステップから効かせる（フレームの区切りで決めない）
    m_carController->SetControlStartTime(m_goLocalMs);
    return true;
}

RaceState RaceFlowController::ToStartPhase(float secondsUntilGo)
{
    if (secondsUntilGo > COUNTDOWN_SEC)   return RaceState::WaitSync;
    if (secondsUntilGo > 0.0f)            return RaceState::Countdown;
    if (secondsUntilGo > -GO_DISPLAY_SEC) return RaceState::Go;
    return RaceState::Racing;
}

void RaceFlowController::EnterStartPhase(RaceState current, RaceState next)
{
    m_pRaceManager->SetState(next);

    // 導入が終わったらカメラを通常に戻す
    if (current == RaceState::WaitSync)
    {
        m_cameraComp->SetCinematicMode(false);
    }

    switch (next)
    {
    case RaceState::Countdown:
        m_sound->Play(SOUND_LABEL::CountdownSE);
        break;

    case RaceState::Go:
        m_carController->SetControlEnabled(true);
        m_sound->Play(SOUND_LABEL::GoSE);
        m_sound->Play(SOUND_LABEL::GameBGM);
        break;

    case RaceState::Racing:
        // 読み込みが遅れてGOを過ぎていた場合も、ここで操作とBGMを始める
        m_carController->SetControlEnabled(true);
        if (!m_sound->IsPlaying(SOUND_LABEL::GameBGM))
        {
            m_sound->Play(SOUND_LABEL::GameBGM);
        }
        break;

    default:
        break;
    }
}

bool RaceFlowController::ConsumeReplayRequest()
{
    const bool isRequested = m_isReplayRequested;
    m_isReplayRequested = false;
    return isRequested;
}

bool RaceFlowController::CanRequestReplay() const
{
    if (!m_pRaceManager) return false;

    const RaceState state = m_pRaceManager->GetState();
    return state == RaceState::Ranking || state == RaceState::ResultSelect;
}

bool RaceFlowController::CheckReplayRequest()
{
    if (!(m_input->GetKeyTrigger(VK_R) || m_input->GetButtonTrigger(XINPUT_Y))) return false;

    m_sound->Play(SOUND_LABEL::DecisionSE);
    StopRaceSounds();
    m_isReplayRequested = true;
    return true;
}

void RaceFlowController::ProcessRankingState()
{
    if (CheckReplayRequest()) return;

    if (m_input->GetKeyTrigger(VK_RETURN) || m_input->GetButtonTrigger(XINPUT_A))
    {
        m_pRaceManager->SetState(RaceState::ResultSelect);
    }
}

void RaceFlowController::ProcessResultSelectState()
{
    if (CheckReplayRequest()) return;

    const float stickY = m_input->GetLeftAnalogStick().y;
    const bool upInput = m_input->GetKeyTrigger(VK_UP) || m_input->GetButtonTrigger(XINPUT_UP) || (stickY > 0.5f && !m_stickMoved);
    const bool downInput = m_input->GetKeyTrigger(VK_DOWN) || m_input->GetButtonTrigger(XINPUT_DOWN) || (stickY < -0.5f && !m_stickMoved);

    if (upInput)
    {
        m_sound->Play(SOUND_LABEL::CursorSE);
        m_resultCursorIndex--;
        if (m_resultCursorIndex < 0) m_resultCursorIndex = 2;
        m_stickMoved = true;
    }
    else if (downInput)
    {
        m_sound->Play(SOUND_LABEL::CursorSE);
        m_resultCursorIndex++;
        if (m_resultCursorIndex > 2) m_resultCursorIndex = 0;
        m_stickMoved = true;
    }

    if (std::abs(stickY) < 0.2f) m_stickMoved = false;

    if (!(m_input->GetKeyTrigger(VK_RETURN) || m_input->GetButtonTrigger(XINPUT_A))) return;

    m_sound->Play(SOUND_LABEL::DecisionSE);
    StopRaceSounds();

    IRaceNetwork& net = *m_network;

    switch (m_resultCursorIndex)
    {
    case 0: // タイトルへ
        net.LeaveOnline();
        SceneManager::Instance().ChangeScene(std::make_unique<TitleScene>(), m_pDevice);
        break;

    case 1: // ロビーへ（オンラインからは抜ける）
        net.LeaveOnline();
        SceneManager::Instance().ChangeScene(std::make_unique<LobbyScene>(), m_pDevice);
        break;

    case 2: // 再戦
        if (net.IsOnlineMode())
        {
            SceneManager::Instance().ChangeScene(std::make_unique<LobbyScene>(), m_pDevice);
        }
        else
        {
            SceneManager::Instance().ChangeScene(std::make_unique<GameScene>(), m_pDevice);
        }
        break;
    }
}

void RaceFlowController::ProcessRaceTransitionLogic(RaceState currentState)
{
    auto& raceData = m_carController->GetRaceData();

    // ゴールした瞬間の演出（ゴールの判定とタイムは RaceManager が決める）
    if (m_pRaceManager->ConsumeGoalEvent())
    {
        m_sound->Play(SOUND_LABEL::GoalSE);

        // 自分の画面のGOAL演出だけを始める
        m_localGoalTimer = 3.0f;

        // ゴール後はAIが運転する
        StartAutoDrive();

        // タイムをサーバーへ報告する（着順はサーバーが全員分をそろえて決める）
        m_network->ReportFinish(m_pRaceManager->GetLocalFinishTimeMs());
        return;
    }

    // 結果が出た時点で未完走なら、AIに任せて走らせる
    if (currentState == RaceState::Ranking && !raceData.IsFinished())
    {
        raceData.SetFinished(true);
        StartAutoDrive();
    }
}

void RaceFlowController::StartAutoDrive()
{
    // 目指す地点はレースのルール側（コースと今いるポイントを知っている RaceManager）に毎回聞く
    // RaceManager も自車もシーンが持ち、レースの間ずっと生きている。AI が目標を聞くのは自車の更新の中だけで、
    // シーンを片付ける途中には呼ばれないので、指したままでよい
    const RaceManager* raceManager = m_pRaceManager;
    m_carController->SetInputStrategy(std::make_unique<AIInput>(
        [raceManager]() { return raceManager->GetAutoDriveTarget(); }));
}

bool RaceFlowController::IsConnectionLost() const
{
    return m_network && m_network->GetConnectionState() == ConnectionState::Lost;
}

void RaceFlowController::ProcessConnectionLostState()
{
    m_carController->SetControlEnabled(false);

    if (m_input->GetKeyTrigger(VK_RETURN) || m_input->GetButtonTrigger(XINPUT_A))
    {
        m_sound->Play(SOUND_LABEL::DecisionSE);
        StopRaceSounds();

        m_network->LeaveOnline();
        SceneManager::Instance().ChangeScene(std::make_unique<TitleScene>(), m_pDevice);
    }
}

void RaceFlowController::StopRaceSounds()
{
    m_sound->Stop(SOUND_LABEL::AcceleratorSE);
    m_sound->Stop(SOUND_LABEL::CurveSE);
    m_sound->Stop(SOUND_LABEL::GameBGM);
}