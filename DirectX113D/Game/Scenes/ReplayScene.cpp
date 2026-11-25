#include "Game/Scenes/ReplayScene.h"
#include "Engine/Core/TimeManager.h"
#include "Game/Config/GameConfig.h"
#include "Engine/Scene/SceneManager.h"
#include "Game/Scenes/LobbyScene.h"
#include "Engine/Resource/ModelFactory.h"
#include "Engine/Graphics/Model/SkyBoxComponent.h"
#include "Game/Car/CarFactory.h"
#include "Engine/Core/FixedStepTimer.h"
#include "Network/Session/ILobbyNetwork.h"
#include "Engine/Graphics/LightingManager.h"
#include "Engine/Graphics/Effect/PostProcess.h"
#include "Engine/Graphics/Effect/ParticleSystem.h"
#include "Engine/Input/IInputDevice.h"
#include "Engine/Audio/ISoundPlayer.h"

#include <imgui.h>
#include <algorithm>
#include <cstdio>
#include <utility>

ReplayScene::ReplayScene(ReplayData data)
    : m_data(std::move(data))
{
}

void ReplayScene::Init(ID3D11Device* device)
{
    m_pDevice = device;
    TimeManager::Instance().Init();

    InitStage();
    InitCars();
    InitCamera();
    m_carStreams.Init(m_pDevice, m_data, m_allOffset.scale, m_carParts);
    m_items.Init(m_pDevice, m_stageManager, m_data.itemEvents, m_data.myClientId);

    // 最初から再生する（GO の3秒前から。記録がそれより後から始まっていれば、記録の最初から）
    constexpr int32_t PRE_GO_MS = 3000;
    m_clock.Init((std::max)(m_data.GetStartMs(), -PRE_GO_MS), m_data.GetEndMs() + END_MARGIN_MS);

    ParticleSystem::Instance().Clear();

    // レースの速度の演出（ブラー）を持ち越さない
    if (auto* pp = PostProcessAccess::Get())
    {
        pp->SetSpeed(0.0f);
    }
}

// --------------------------------------------------------
// 初期化
// --------------------------------------------------------
void ReplayScene::InitStage()
{
    auto skyObject = std::make_unique<GameObject>();
    skyObject->AddComponent<SkyBoxComponent>(m_pDevice);
    m_gameObjects.push_back(std::move(skyObject));

    // 車パーツの姿勢・大きさと、カメラの距離・高さは本編と同じファイルから読む（カメラの位置は車を追うので使わない）
    DirectX::XMFLOAT3 cameraEye{};
    DirectX::XMFLOAT3 cameraTarget{};
    GameConfig::LoadTransformConfig("Asset/Config/transform.json",
        cameraEye, cameraTarget, m_cameraDistance, m_cameraHeight, m_allOffset, m_objectTransforms);
    m_carParts = MakeCarPartsTransforms(m_objectTransforms);

    m_stageManager.Init(m_pDevice, "Asset/Config/map.json");
    ModelFactory::Instance().GetType(m_pDevice, "#Plane");
}

void ReplayScene::InitCars()
{
    // 自車は記録をなぞる部品で動かす（見た目の部品は本編と同じ）
    auto localCar = CarFactory::CreateReplayCar(m_pDevice, m_data.localFrames, m_allOffset.scale, m_carParts);
    m_localCarObject = localCar.get();
    m_localDrive = localCar->GetComponent<ReplayCarDrive>();
    m_gameObjects.push_back(std::move(localCar));
}

void ReplayScene::InitCamera()
{
    m_cameraObject = std::make_unique<GameObject>();
    m_cameraComp = m_cameraObject->AddComponent<CameraComponent>(1280.0f, 720.0f);
    m_cameraComp->GetDistance() = m_cameraDistance;
    m_cameraComp->GetHeight() = m_cameraHeight;

    // 最初のフレームから車の後ろにいるよう、車を最初の位置に置いてからカメラを寄せる
    m_localDrive->SetDisplayTime(m_data.GetStartMs(), 0.0f);
    m_localCarObject->Update();

    m_cameraTarget = m_localCarObject;
    m_cameraComp->SetFollowTarget(m_cameraTarget);
    m_cameraComp->SnapToTarget();
}

// --------------------------------------------------------
// 更新
// --------------------------------------------------------
void ReplayScene::Update()
{
    InputDevice().Update();

    const float dt = TimeManager::Instance().GetDeltaTime();

    // オンラインのまま見ている時は、接続が切れないよう受信と生存確認だけ続ける（ロビーと同じ）
    ILobbyNetwork& net = LobbyNetwork();
    if (net.IsOnlineMode())
    {
        net.UpdateLobby();
    }

    // 操作を先に受け付ける（画面の幅もここで決まり、このフレームのゲーム画面の置き場所に使われる）
    HandleInput();
    DrawEditorPanels();

    m_clock.Advance(dt);
    m_carStreams.Receive(GetNowMs());
    UpdateVisuals();
    UpdateCamera(dt);

    // 時間が進んでいる間だけ、ずれをグラフに足す（一時停止中に同じ値が並ばないように）
    if (!m_clock.IsPaused())
    {
        m_gapMonitor.Record(MeasureCarGap());
    }
}

void ReplayScene::HandleInput()
{
    if (InputDevice().GetKeyTrigger(VK_RETURN) || InputDevice().GetButtonTrigger(XINPUT_B))
    {
        ExitReplay();
        return;
    }

    if (InputDevice().GetKeyTrigger(VK_SPACE) || InputDevice().GetButtonTrigger(XINPUT_A))
    {
        TogglePause();
    }

    if (InputDevice().GetKeyTrigger(VK_LEFT) || InputDevice().GetButtonTrigger(XINPUT_LEFT))
    {
        SeekTo(GetNowMs() - SEEK_STEP_MS);
    }
    if (InputDevice().GetKeyTrigger(VK_RIGHT) || InputDevice().GetButtonTrigger(XINPUT_RIGHT))
    {
        SeekTo(GetNowMs() + SEEK_STEP_MS);
    }

    if (InputDevice().GetKeyTrigger(VK_UP) || InputDevice().GetButtonTrigger(XINPUT_UP))
    {
        m_clock.SpeedUp();
    }
    if (InputDevice().GetKeyTrigger(VK_DOWN) || InputDevice().GetButtonTrigger(XINPUT_DOWN))
    {
        m_clock.SlowDown();
    }

    // 見る車を順に切り替える（自車 → 他車を ID の小さい順 → 自車）
    if (InputDevice().GetKeyTrigger(VK_TAB) || InputDevice().GetButtonTrigger(XINPUT_X))
    {
        const int targetCount = 1 + static_cast<int>(m_carStreams.GetCarIds().size());
        m_cameraIndex = (m_cameraIndex + 1) % targetCount;
    }

    // カメラの置き方を順に切り替える（後ろ → 横 → 真上）
    if (InputDevice().GetKeyTrigger(VK_C) || InputDevice().GetButtonTrigger(XINPUT_Y))
    {
        m_inspectionCamera.CycleMode();
    }
}

void ReplayScene::TogglePause()
{
    // 最後まで再生して止まっている時は、最初から再生し直す（飛ぶのは車の通信も流し直すのでシーンで行う）
    if (m_clock.IsStoppedAtEnd())
    {
        SeekTo(m_clock.GetStartMs());
    }
    m_clock.TogglePause();
}

void ReplayScene::UpdateVisuals()
{
    // 本編と同じく、自車も他車も「今 − 1ステップ」の時刻で描く（そろえないと並びがずれる）
    const int32_t nowMs = GetNowMs();
    m_items.Update(nowMs);
    m_localDrive->SetDisplayTime(nowMs - static_cast<int32_t>(FixedStepTimer::STEP_MS), m_clock.GetPlaybackRate());
    m_carStreams.UpdateDisplay(nowMs);

    for (auto& obj : m_gameObjects)
    {
        obj->Update();
    }
}

void ReplayScene::UpdateCamera(float dt)
{
    // 選んだ他車がまだいない・通信が途絶えて見えていない時は、自車を見る
    const RemoteCarDrive* watched = FindWatchedRemoteCar();
    GameObject* target = watched ? watched->GetOwner() : m_localCarObject;

    // 見る車が変わった時は、補間せずにすぐ新しい車へ回る
    const InspectionCamera::Mode mode = m_inspectionCamera.GetMode();
    const bool isTargetChanged = (target != m_cameraTarget);
    if (isTargetChanged)
    {
        m_cameraTarget = target;
        m_cameraComp->SetFollowTarget(target);
        m_inspectionCamera.ResetHeading();
    }

    if (mode == InspectionCamera::Mode::Follow)
    {
        // 横・真上から戻ってきた時も、遠くから飛んでこないよう、すぐ後ろへ回る
        if (isTargetChanged || m_lastCameraMode != InspectionCamera::Mode::Follow)
        {
            m_cameraComp->SnapToTarget();
        }
        m_cameraObject->Update();
    }
    else
    {
        m_inspectionCamera.Apply(MakeCameraSubject(), dt, *m_cameraComp);
    }
    m_lastCameraMode = mode;

    m_view = m_cameraComp->GetView();
    m_proj = m_cameraComp->GetProj();
    LightingManager::Instance().SetCameraPos(m_cameraComp->GetEye());
}

void ReplayScene::SeekTo(int32_t targetMs)
{
    targetMs = m_clock.Clamp(targetMs);

    // 戻る時は、他車と相手の画面での自車を最初から作り直す（ずれの計測の履歴も捨てる。集計は残る）
    int32_t fromMs = GetNowMs();
    if (targetMs < fromMs)
    {
        m_carStreams.Restart();
        fromMs = m_clock.GetStartMs();
    }

    // 途中も1ステップずつ流す（届いた時刻ごとに当てないと、なめらかにつなぐ補正の起点が変わってしまう）
    for (int32_t t = fromMs; t < targetMs; t += static_cast<int32_t>(FixedStepTimer::STEP_MS))
    {
        m_carStreams.Receive(t);
    }

    m_clock.SetNowMs(targetMs);

    // 飛んだ先とつながらないので、ずれのグラフは消す
    m_gapMonitor.Clear();
}

void ReplayScene::ExitReplay()
{
    SoundPlayer().Play(SOUND_LABEL::DecisionSE);

    // オンラインのままならロビーで再戦を待ち、ソロならロビーの最初へ（LobbyScene が接続の状態を見て分ける）
    SceneManager::Instance().ChangeScene(std::make_unique<LobbyScene>(), m_pDevice);
}

// --------------------------------------------------------
// 見ている車
// --------------------------------------------------------
const RemoteCarDrive* ReplayScene::FindWatchedRemoteCar() const
{
    if (m_cameraIndex <= 0) return nullptr;

    return m_carStreams.FindRemoteCar(m_carStreams.GetCarIds()[m_cameraIndex - 1]);
}

InspectionCamera::Subject ReplayScene::MakeCameraSubject() const
{
    InspectionCamera::Subject subject;
    subject.position = m_cameraTarget->GetPos();

    if (const RemoteCarDrive* drive = FindWatchedRemoteCar())
    {
        // 向きは、ずれを前後・横に分ける向きと同じにする（カメラで見たずれと、数字がそろうように）
        subject.courseDeg = ReplayGapMonitor::ToCourseDeg(drive->GetVelX(), drive->GetVelZ(), drive->GetRotY());

        // 届いたままの位置を出している時は、それも画面に入れる
        if (m_carStreams.IsGhostVisible() && !drive->IsFinished())
        {
            const TransformData ghost = drive->GetReceivedPose();
            subject.hasGhost = true;
            subject.ghostPosition = { ghost.posX, ghost.posY, ghost.posZ };
        }
        return subject;
    }

    // 自車は記録の速度で向きを決める（一時停止中も向きが変わらないように、再生の速さを掛ける前の値を使う）
    const ReplayCarFrame frame = m_localDrive->GetDisplayedFrame();
    subject.courseDeg = ReplayGapMonitor::ToCourseDeg(frame.velX, frame.velZ, frame.rotY);

    // 相手の画面での自車も画面に入れる
    if (const RemoteCarDrive* seen = m_carStreams.FindSeenLocalCar())
    {
        subject.hasGhost = true;
        subject.ghostPosition = seen->GetOwner()->GetPos();
    }
    return subject;
}

std::optional<ReplayGapMonitor::CarGap> ReplayScene::MeasureCarGap() const
{
    // 他車：届いたままの位置から、予想した位置まで（補間で描いた位置とも比べる）
    if (const RemoteCarDrive* drive = FindWatchedRemoteCar())
    {
        return ReplayGapMonitor::MeasureRemote(*drive, m_carStreams.FindInterpolator(drive->GetId()),
            m_carStreams.GetInterpolationBufferMs());
    }

    // 自車：本当の位置（記録）から、相手の画面に映っていた位置まで
    if (m_cameraIndex == 0)
    {
        if (const RemoteCarDrive* seen = m_carStreams.FindSeenLocalCar())
        {
            return ReplayGapMonitor::MeasureLocal(m_localDrive->GetDisplayedFrame(), *seen, m_data.myClientId);
        }
    }
    return std::nullopt;
}

// --------------------------------------------------------
// 描画
// --------------------------------------------------------
void ReplayScene::Draw(ID3D11DeviceContext* context)
{
    m_stageManager.Draw(context, m_view, m_proj);

    // 空と、本当の自車
    for (auto& obj : m_gameObjects)
    {
        obj->Draw(context, m_view, m_proj);
    }

    // 他車（届いたままの位置のゴーストも、本編と同じ描き方）
    m_carStreams.DrawRemoteCars(context, m_view, m_proj);

    // アイテムの箱（少し透けるので、不透明な物体の後に描く）
    m_items.Draw(context, m_view, m_proj, GetNowMs());

    // 比べる用：補間で描いた他車と、相手の画面に映っていた自車（どちらも半透明なので最後に描く）
    m_carStreams.DrawComparisons(context, m_view, m_proj);
}

// --------------------------------------------------------
// 画面（タイトル・レースと同じ並び）
// --------------------------------------------------------
void ReplayScene::DrawEditorPanels()
{
    m_editorPanels.BeginInspector("リプレイ");

    // 再生の操作は、タブを切り替えても常に見えるように上に置く
    DrawPlaybackControls();
    ImGui::Separator();

    // 下にボタンの場所を空けて、残りをタブに使う（高さを負にすると「下から◯ピクセル空ける」意味）
    const float footerHeight = ImGui::GetFrameHeightWithSpacing() * 2.0f + 12.0f;
    ImGui::BeginChild("ReplayBody", ImVec2(0.0f, -footerHeight));

    // 折り返しはウィンドウごとの設定なので、子ウィンドウの中でももう一度決める
    ImGui::PushTextWrapPos(0.0f);
    if (ImGui::BeginTabBar("ReplayTabs"))
    {
        if (ImGui::BeginTabItem("カメラ###ReplayCamera"))
        {
            DrawCameraTab();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("予想###ReplayPrediction"))
        {
            m_carStreams.DrawPredictionGUI();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("悪い回線###ReplayImpairment"))
        {
            m_carStreams.DrawNetworkGUI();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("アイテム###ReplayItems"))
        {
            DrawItemTab();
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    ImGui::PopTextWrapPos();
    ImGui::EndChild();

    // ---- 下に固定 ----
    ImGui::Separator();
    ImGui::TextDisabled("Space/A 再生　←→ 5秒　↑↓ 速さ　Tab/X 見る車　C/Y カメラ　Enter/B 戻る");
    const bool isExitRequested = ImGui::Button("ロビーへ戻る", ImVec2(-1.0f, 26.0f));

    m_editorPanels.EndInspector();

    // パネルの幅が決まったので、ゲーム画面の下にずれのモニターを置く
    m_editorPanels.DrawBottomPanel("ずれの確認", [this] { m_gapMonitor.Draw(MeasureCarGap()); }); 

    // シーンの切り替えはパネルを閉じてから行う
    if (isExitRequested)
    {
        ExitReplay();
    }
}

void ReplayScene::DrawPlaybackControls()
{
    const float nowSec = static_cast<float>(GetNowMs()) / 1000.0f;
    const float startSec = static_cast<float>(m_clock.GetStartMs()) / 1000.0f;
    const float endSec = static_cast<float>(m_clock.GetEndMs()) / 1000.0f;
    ImGui::Text("%s　%.1f 秒 ／ %.1f 秒（GO から）", m_clock.IsPaused() ? "一時停止" : "再生中", nowSec, endSec);

    float seekSec = nowSec;
    ImGui::PushItemWidth(-1.0f);
    if (ImGui::SliderFloat("##Seek", &seekSec, startSec, endSec, "%.1f 秒"))
    {
        SeekTo(static_cast<int32_t>(seekSec * 1000.0f));
    }
    ImGui::PopItemWidth();

    if (ImGui::Button(m_clock.IsPaused() ? "再生" : "一時停止"))
    {
        TogglePause();
    }
    ImGui::SameLine();
    if (ImGui::Button("最初から"))
    {
        SeekTo(m_clock.GetStartMs());
    }
    ImGui::SameLine();
    if (ImGui::Button("-5秒")) SeekTo(GetNowMs() - SEEK_STEP_MS);
    ImGui::SameLine();
    if (ImGui::Button("+5秒")) SeekTo(GetNowMs() + SEEK_STEP_MS);

    ImGui::TextUnformatted("速さ");
    for (int i = 0; i < ReplayClock::SPEED_COUNT; ++i)
    {
        ImGui::SameLine();
        char label[16];
        snprintf(label, sizeof(label), "%.2gx##Speed", ReplayClock::SPEEDS[i]);
        if (ImGui::RadioButton(label, m_clock.GetSpeedIndex() == i)) m_clock.SetSpeedIndex(i);
    }

    if (m_carStreams.IsCarParamsMismatch())
    {
        ImGui::TextColored(ImVec4(1.0f, 0.6f, 0.0f, 1.0f), "記録した時と車の性能が違います（物理の予想が記録した時と変わります）");
    }
}

void ReplayScene::DrawCameraTab()
{
    // ---- 見る車 ----
    ImGui::SeparatorText("見る車");
    if (ImGui::RadioButton("自車##Watch", m_cameraIndex == 0)) m_cameraIndex = 0;
    const std::vector<uint8_t>& remoteIds = m_carStreams.GetCarIds();
    for (int i = 0; i < static_cast<int>(remoteIds.size()); ++i)
    {
        ImGui::SameLine();
        char label[32];
        snprintf(label, sizeof(label), "ID %d##Watch", static_cast<int>(remoteIds[i]));
        if (ImGui::RadioButton(label, m_cameraIndex == i + 1)) m_cameraIndex = i + 1;
    }
    if (remoteIds.empty())
    {
        ImGui::TextDisabled("この記録には他車がいません（ソロのレース）");
    }
    else
    {
        ImGui::TextDisabled("自車：本当の位置と、相手の画面に映っていた位置のずれ ／ 他車：届いた位置と、予想した位置のずれ");
    }

    // ---- カメラの置き方 ----
    ImGui::SeparatorText("カメラの置き方");
    m_inspectionCamera.DrawGUI();

    // ---- 表示（どの車を描くかと、補間の余裕） ----
    m_carStreams.DrawDisplayGUI();
}

void ReplayScene::DrawItemTab()
{
    // 「見る」を押されたら、その場面の少し前から一番遅い速さで再生する
    if (const std::optional<int32_t> jumpMs = m_items.DrawGUI(GetNowMs()))
    {
        SeekTo(*jumpMs);
        m_clock.PlayAtSlowest();
    }
}