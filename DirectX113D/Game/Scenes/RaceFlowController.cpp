#include "Game/Scenes/RaceFlowController.h"

#include "Game/Car/CarController.h"
#include "Engine/Graphics/Camera/Camera.h"
#include "Engine/Utility/TransformData.h"
#include "Game/Car/ICarInput.h"
#include "Engine/Input/IInputDevice.h"
#include "Engine/Audio/ISoundPlayer.h"
#include "Network/Session/IRaceNetwork.h"
#include "Network/Session/IConnectionStatus.h"
#include "Network/Session/ServerConnection.h"
#include "Engine/Core/IClock.h"
#include "Engine/Scene/SceneManager.h"
#include "Game/Scenes/TitleScene.h"
#include "Game/Scenes/LobbyScene.h"
#include "Game/Scenes/GameScene.h"

#include "Game/Bot/BotDriver.h"
#include "Game/Race/IRaceCourse.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <utility>
#include <vector>

namespace
{
    constexpr float AUTO_DRIVE_SPEED_SCALE = 0.5f; ///< ゴールした後の自動運転で出す最高速の割合（bot のゴール後と同じ。ゆっくり流す）
}

void RaceFlowController::Init(RaceManager* raceManager,
    CarController* carController,
    Camera* camera,
    const TransformData* allOffset,
    IRaceNetwork* network,
    const IConnectionStatus* connection,
    ISoundPlayer* sound,
    const IInputDevice* input,
    const IClock* clock,
    ID3D11Device* device)
{
    m_pRaceManager = raceManager;
    m_network = network;
    m_connection = connection;
    m_sound = sound;
    m_input = input;
    m_carController = carController;
    m_camera = camera;
    m_pAllOffset = allOffset;
    m_pDevice = device;
    m_clock = clock;

    // スタートの時刻は、通信と時計から決める
    if (network && clock) m_countdown.Init(*network, *clock);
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
    case RaceState::Go:           ProcessStartSequence(dt);   break;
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

void RaceFlowController::ProcessStartSequence(float dt)
{
    const RaceState current = m_pRaceManager->GetState();
    if (current == RaceState::WaitSync)
    {
        m_carController->SetControlEnabled(false);
    }

    // いつ GO か・今どの段階か・音を鳴らすかは StartCountdown が時計と通信から決める
    const StartCountdownStep step = m_countdown.Update(current, m_pRaceManager->GetCountdownTimer());

    if (step.goResolvedMs)
    {
        // レースタイムもGOの時刻から数える
        m_pRaceManager->SetRaceStartTime(*step.goResolvedMs);

        // 操作も、GOの時刻から始まる物理のステップから効かせる（フレームの区切りで決めない）
        m_carController->SetControlStartTime(*step.goResolvedMs);
    }
    if (!step.hasGoTime)
    {
        // ほかの人の読み込みを待つ間も、最初の構図で待つ
        UpdateStartCamera(dt);
        return;
    }

    if (step.phase != current)
    {
        EnterStartPhase(current, step.phase);
    }
    else if (step.shouldBeep)
    {
        // 秒が切り替わった瞬間に 2, 1 の音を鳴らす
        m_sound->Play(SOUND_LABEL::CountdownSE);
    }

    m_pRaceManager->SetCountdownTimer(step.timer);
    UpdateStartCamera(dt);
}

void RaceFlowController::UpdateStartCamera(float dt)
{
    if (!m_isStartCameraPlaying || !m_camera || !m_clock) return;

    // 読み込み直後の1フレームは dt がとても大きいので、そこで一気に明るくならないようにする
    m_startCameraSec += (std::min)(dt, 1.0f / 30.0f);

    float progress = 0.0f;
    if (const std::optional<uint32_t> goMs = m_countdown.GetGoLocalTime())
    {
        const float secondsUntilGo = static_cast<float>(static_cast<int32_t>(*goMs - m_clock->NowMs())) / 1000.0f;
        progress = StartCameraWork::ToProgress(secondsUntilGo, StartCountdown::COUNTDOWN_SEC);
    }

    StartCameraWork::Scene scene;
    scene.carPos = { m_pAllOffset->posX, m_pAllOffset->posY, m_pAllOffset->posZ };
    scene.carYawDeg = m_pAllOffset->rotY;
    scene.hasLeadCar = m_leadCarPos.has_value();
    scene.leadPos = m_leadCarPos.value_or(DirectX::XMFLOAT3{});
    scene.chaseDistance = m_camera->GetDistance();
    scene.chaseHeight = m_camera->GetHeight();
    scene.chaseLookRatio = m_camera->GetTuning().lookHeightRatio;

    const StartCameraPose pose = StartCameraWork::Evaluate(scene, progress);
    m_camera->SetScriptedPose(pose.eye, pose.target);
}

void RaceFlowController::EndStartCamera()
{
    if (!m_isStartCameraPlaying) return;
    m_isStartCameraPlaying = false;
    m_camera->EndScripted();
}

float RaceFlowController::GetStartFadeAlpha() const
{
    if (!m_isStartCameraPlaying) return 0.0f;
    return std::clamp(1.0f - m_startCameraSec / StartCameraWork::FADE_SEC, 0.0f, 1.0f);
}

void RaceFlowController::EnterStartPhase(RaceState current, RaceState next)
{
    m_pRaceManager->SetState(next);

    // 導入が終わったらカメラを通常に戻す
    if (current == RaceState::WaitSync)
    {
        EndStartCamera();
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

    // 上下で選ぶ（端まで行ったら反対の端へ回る）
    const int move = m_cursorInput.Read(*m_input);
    if (move != 0)
    {
        m_sound->Play(SOUND_LABEL::CursorSE);
        m_resultCursorIndex = (m_resultCursorIndex + move + RESULT_ITEM_COUNT) % RESULT_ITEM_COUNT;
    }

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
    // bot と同じ運転で走らせる（自分の車と同じ物理で先を試し、道の端を越える操作は選ばない）
    // 前の「中心線の数点先へハンドルを向けるだけ」の運転は、カーブの手前で減速できず、M字のコースのヘアピンでダートへ出ていた
    if (const IRaceCourse* course = m_pRaceManager->GetCourse())
    {
        const int count = course->GetTotalPointsCount();
        std::vector<DirectX::XMFLOAT3> points;
        points.reserve(static_cast<size_t>((std::max)(count, 0)));
        for (int i = 0; i < count; ++i)
        {
            points.push_back(course->GetCenterPoint(i));
        }

        // スタート位置は使わない（並べるのは bot だけ）
        BotCourseLine line(std::move(points), course->GetGoalLineIndex(), {});
        if (line.IsValid())
        {
            CarController* car = m_carController;
            m_carController->SetInputStrategy(std::make_unique<CourseDriveInput>(
                std::move(line), car->GetCarParams(),
                [car]() { return DirectX::XMFLOAT2{ car->GetVelocityX(), car->GetVelocityZ() }; },
                AUTO_DRIVE_SPEED_SCALE));
            return;
        }
    }

    // コースが無い時（作りかけのマップなど）は、前の運転で走らせる
    // 目指す地点はレースのルール側（コースと今いるポイントを知っている RaceManager）に毎回聞く
    // RaceManager も自車もシーンが持ち、レースの間ずっと生きている。AI が目標を聞くのは自車の更新の中だけで、
    // シーンを片付ける途中には呼ばれないので、指したままでよい
    const RaceManager* raceManager = m_pRaceManager;
    m_carController->SetInputStrategy(std::make_unique<AIInput>(
        [raceManager]() { return raceManager->GetAutoDriveTarget(); }));
}

bool RaceFlowController::IsConnectionLost() const
{
    return m_connection && m_connection->GetConnectionState() == ConnectionState::Lost;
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