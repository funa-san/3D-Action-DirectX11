#include "ReplayScene.h"
#include "TimeManager.h"
#include "GameConfig.h"
#include "SceneManager.h"
#include "LobbyScene.h"
#include "ModelFactory.h"
#include "SkyBoxComponent.h"
#include "CarFactory.h"
#include "CarController.h"
#include "CarPhysics.h"
#include "FixedStepTimer.h"
#include "MultiplayerManager.h"
#include "LightingManager.h"
#include "PostProcess.h"
#include "ParticleSystem.h"
#include "Input.h"
#include "Sound.h"

#include <imgui.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <utility>

namespace
{
    /// 「相手に届くまでの時間」のスライダーの上限
    constexpr int MAX_SENT_DELAY_MS = 500;
}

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
    InitNetwork();
    m_items.Init(m_pDevice, m_stageManager, m_data.itemEvents, m_data.myClientId);

    // 最初から再生する（GO の3秒前から。記録がそれより後から始まっていれば、記録の最初から）
    constexpr int32_t PRE_GO_MS = 3000;
    m_startMs = (std::max)(m_data.GetStartMs(), -PRE_GO_MS);
    m_endMs = m_data.GetEndMs() + END_MARGIN_MS;
    m_timeMs = m_startMs;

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

void ReplayScene::InitNetwork()
{
    // 予想に使う車の性能（本編と同じファイルを読む。他車も、相手の画面での自車も同じ値で予想する）
    CarPhysicsParams carParams;
    CarPhysics::LoadParams(CarPhysics::CONFIG_PATH, carParams);
    m_remoteCars.SetCarParams(carParams);
    m_seenLocalCar.SetCarParams(carParams);

    // 記録した時と性能が違うと、物理の予想は記録した時と同じ動きにならない（再生はできるので、知らせるだけ）
    m_isCarParamsMismatch = (CarPhysics::HashParams(carParams) != m_data.carParamsHash);

    // 他車：届いたパケットを、本物の回線で届いた時刻のまま流す
    m_receiver.Init(m_data.packets, m_data.goServerMs);

    // 相手の画面での自車：送ったパケットを、送った時刻に出発させ、相手に届くまでの時間だけ遅らせて流す
    // 相手の回線は分からないので、届くまでの時間は自分の RTT（自分→サーバー と サーバー→相手 が同じくらいとみなす）を目安にする
    m_sentAsArrivals.clear();
    m_sentAsArrivals.reserve(m_data.sentPackets.size());
    for (const ReplaySentPacket& sent : m_data.sentPackets)
    {
        m_sentAsArrivals.push_back({ sent.sentMs, sent.packet });
    }
    m_sentReceiver.Init(m_sentAsArrivals, m_data.goServerMs);
    m_sentReceiver.SetBaseDelayMs(static_cast<int>(m_data.rttMs));

    // 送ったパケットが無い記録（ソロのレース）では出さない
    m_showSeenLocalCar = !m_sentAsArrivals.empty();
}

// --------------------------------------------------------
// 更新
// --------------------------------------------------------
void ReplayScene::Update()
{
    Input::Update();

    const float dt = TimeManager::Instance().GetDeltaTime();

    // オンラインのまま見ている時は、接続が切れないよう受信と生存確認だけ続ける（ロビーと同じ）
    auto& net = MultiplayerManager::Instance();
    if (net.IsOnlineMode())
    {
        net.UpdateLobby();
    }

    // 操作を先に受け付ける（画面の幅もここで決まり、このフレームのゲーム画面の置き場所に使われる）
    HandleInput();
    DrawEditorPanels();

    AdvanceTime(dt);
    ReceiveNetwork(GetNowMs());
    UpdateVisuals();
    UpdateCamera(dt);

    // 時間が進んでいる間だけ、ずれをグラフに足す（一時停止中に同じ値が並ばないように）
    if (!m_isPaused)
    {
        m_gapMonitor.Record(MeasureCarGap());
    }
}

void ReplayScene::HandleInput()
{
    if (Input::GetKeyTrigger(VK_RETURN) || Input::GetButtonTrigger(XINPUT_B))
    {
        ExitReplay();
        return;
    }

    if (Input::GetKeyTrigger(VK_SPACE) || Input::GetButtonTrigger(XINPUT_A))
    {
        TogglePause();
    }

    if (Input::GetKeyTrigger(VK_LEFT) || Input::GetButtonTrigger(XINPUT_LEFT))
    {
        SeekTo(GetNowMs() - SEEK_STEP_MS);
    }
    if (Input::GetKeyTrigger(VK_RIGHT) || Input::GetButtonTrigger(XINPUT_RIGHT))
    {
        SeekTo(GetNowMs() + SEEK_STEP_MS);
    }

    if (Input::GetKeyTrigger(VK_UP) || Input::GetButtonTrigger(XINPUT_UP))
    {
        m_speedIndex = (std::min)(m_speedIndex + 1, static_cast<int>(std::size(SPEEDS)) - 1);
    }
    if (Input::GetKeyTrigger(VK_DOWN) || Input::GetButtonTrigger(XINPUT_DOWN))
    {
        m_speedIndex = (std::max)(m_speedIndex - 1, 0);
    }

    // 見る車を順に切り替える（自車 → 他車を ID の小さい順 → 自車）
    if (Input::GetKeyTrigger(VK_TAB) || Input::GetButtonTrigger(XINPUT_X))
    {
        const int targetCount = 1 + static_cast<int>(m_receiver.GetCarIds().size());
        m_cameraIndex = (m_cameraIndex + 1) % targetCount;
    }

    // カメラの置き方を順に切り替える（後ろ → 横 → 真上）
    if (Input::GetKeyTrigger(VK_C) || Input::GetButtonTrigger(XINPUT_Y))
    {
        m_inspectionCamera.CycleMode();
    }
}

void ReplayScene::TogglePause()
{
    // 最後まで再生して止まっている時は、最初から再生し直す
    if (m_isPaused && GetNowMs() >= m_endMs)
    {
        SeekTo(m_startMs);
    }
    m_isPaused = !m_isPaused;
}

void ReplayScene::AdvanceTime(float dt)
{
    if (m_isPaused) return;

    m_timeMs += static_cast<double>(dt) * 1000.0 * SPEEDS[m_speedIndex];

    // 最後まで来たら止める
    if (m_timeMs >= m_endMs)
    {
        m_timeMs = m_endMs;
        m_isPaused = true;
    }
}

void ReplayScene::ReceiveNetwork(int32_t nowMs)
{
    // 他車：記録したパケットを本編と同じ受信の処理に流し、届いた状態を本編と同じ他車の処理に渡す
    m_arrivedStates.clear();
    m_receiver.Receive(nowMs, m_arrivedStates);
    m_remoteCars.ApplyStates(m_arrivedStates, m_receiver.GetConditions(), m_pDevice, m_allOffset.scale, m_carParts);

    // 比べる用：同じ届いた状態を、補間の方にも渡す（入力は同じで、描き方だけが違う）
    for (const RemoteCarState& state : m_arrivedStates)
    {
        m_interpolators[state.clientId].AddSnapshot(state);
    }

    // 相手の画面での自車：送ったパケットを、相手と同じ受信と予想の処理に流す
    m_arrivedStates.clear();
    m_sentReceiver.Receive(nowMs, m_arrivedStates);
    m_seenLocalCar.ApplyStates(m_arrivedStates, m_sentReceiver.GetConditions(), m_pDevice, m_allOffset.scale, m_carParts);
}

void ReplayScene::UpdateVisuals()
{
    // 本編と同じく、自車も他車も「今 − 1ステップ」の時刻で描く（そろえないと並びがずれる）
    const int32_t nowMs = GetNowMs();
    m_items.Update(nowMs);
    m_localDrive->SetDisplayTime(nowMs - static_cast<int32_t>(FixedStepTimer::STEP_MS), GetPlaybackRate());
    m_remoteCars.UpdateDisplay(static_cast<uint32_t>(nowMs));
    m_seenLocalCar.UpdateDisplay(static_cast<uint32_t>(nowMs));

    // 補間も同じ「今 − 1ステップ」を基準にする（再生の時刻 + GOのサーバー時刻 = 記録した時のサーバー時刻）
    const uint32_t renderServerMs = static_cast<uint32_t>(nowMs - static_cast<int32_t>(FixedStepTimer::STEP_MS)) + m_data.goServerMs;
    for (auto& [id, interpolator] : m_interpolators)
    {
        interpolator.Update(renderServerMs, m_interpolationBufferMs);
    }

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
    targetMs = std::clamp(targetMs, m_startMs, m_endMs);

    // 戻る時は、他車と相手の画面での自車を最初から作り直す（ずれの計測の履歴も捨てる。集計は残る）
    int32_t fromMs = GetNowMs();
    if (targetMs < fromMs)
    {
        m_receiver.Restart();
        m_remoteCars.Clear();
        m_sentReceiver.Restart();
        m_seenLocalCar.Clear();
        m_interpolators.clear();
        fromMs = m_startMs;
    }

    // 途中も1ステップずつ流す（届いた時刻ごとに当てないと、なめらかにつなぐ補正の起点が変わってしまう）
    for (int32_t t = fromMs; t < targetMs; t += static_cast<int32_t>(FixedStepTimer::STEP_MS))
    {
        ReceiveNetwork(t);
    }

    m_timeMs = targetMs;

    // 飛んだ先とつながらないので、ずれのグラフは消す
    m_gapMonitor.Clear();
}

void ReplayScene::ExitReplay()
{
    Sound::Instance().Play(SOUND_LABEL::DecisionSE);

    // オンラインのままならロビーで再戦を待ち、ソロならロビーの最初へ（LobbyScene が接続の状態を見て分ける）
    SceneManager::Instance().ChangeScene(std::make_unique<LobbyScene>(), m_pDevice);
}

// --------------------------------------------------------
// 見ている車
// --------------------------------------------------------
const RemoteCarDrive* ReplayScene::FindWatchedRemoteCar() const
{
    if (m_cameraIndex <= 0) return nullptr;

    const uint8_t id = m_receiver.GetCarIds()[m_cameraIndex - 1];
    const auto& cars = m_remoteCars.GetCars();
    const auto it = cars.find(id);
    if (it == cars.end() || it->second.drive->IsTimeout()) return nullptr;
    return it->second.drive;
}

const RemoteCarDrive* ReplayScene::FindSeenLocalCar() const
{
    if (!m_showSeenLocalCar) return nullptr;

    const auto& cars = m_seenLocalCar.GetCars();
    const auto it = cars.find(m_data.myClientId);
    if (it == cars.end() || it->second.drive->IsTimeout()) return nullptr;
    return it->second.drive;
}

std::optional<TransformData> ReplayScene::FindInterpolatedPose(uint8_t id) const
{
    const auto it = m_interpolators.find(id);
    if (it == m_interpolators.end() || !it->second.GetPose()) return std::nullopt;

    TransformData pose = *it->second.GetPose();
    pose.scale = m_allOffset.scale;
    return pose;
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
        if (m_showGhost && !drive->IsFinished())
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
    if (const RemoteCarDrive* seen = FindSeenLocalCar())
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
        const auto it = m_interpolators.find(drive->GetId());
        const SnapshotInterpolator* interpolator = (it != m_interpolators.end()) ? &it->second : nullptr;
        return ReplayGapMonitor::MeasureRemote(*drive, interpolator, m_interpolationBufferMs);
    }

    // 自車：本当の位置（記録）から、相手の画面に映っていた位置まで
    if (m_cameraIndex == 0)
    {
        if (const RemoteCarDrive* seen = FindSeenLocalCar())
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
    m_remoteCars.Draw(context, m_view, m_proj, m_showGhost);

    // アイテムの箱（少し透けるので、不透明な物体の後に描く）
    m_items.Draw(context, m_view, m_proj, GetNowMs());

    // 比べる用：補間で描いた他車（同じ車のモデルで、別の姿勢を半透明で描く）
    if (m_showInterpolated)
    {
        for (const auto& [id, car] : m_remoteCars.GetCars())
        {
            if (car.drive->IsTimeout() || car.drive->IsFinished()) continue;
            if (const std::optional<TransformData> pose = FindInterpolatedPose(id))
            {
                car.model->DrawPose(context, m_view, m_proj, *pose, INTERPOLATED_ALPHA);
            }
        }
    }

    // 相手の画面に映っていた自車
    if (m_showSeenLocalCar)
    {
        m_seenLocalCar.Draw(context, m_view, m_proj, false, SEEN_CAR_ALPHA);
    }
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
            DrawPredictionTab();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("悪い回線###ReplayImpairment"))
        {
            DrawNetworkTab();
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
    const float startSec = static_cast<float>(m_startMs) / 1000.0f;
    const float endSec = static_cast<float>(m_endMs) / 1000.0f;
    ImGui::Text("%s　%.1f 秒 ／ %.1f 秒（GO から）", m_isPaused ? "一時停止" : "再生中", nowSec, endSec);

    float seekSec = nowSec;
    ImGui::PushItemWidth(-1.0f);
    if (ImGui::SliderFloat("##Seek", &seekSec, startSec, endSec, "%.1f 秒"))
    {
        SeekTo(static_cast<int32_t>(seekSec * 1000.0f));
    }
    ImGui::PopItemWidth();

    if (ImGui::Button(m_isPaused ? "再生" : "一時停止"))
    {
        TogglePause();
    }
    ImGui::SameLine();
    if (ImGui::Button("最初から"))
    {
        SeekTo(m_startMs);
    }
    ImGui::SameLine();
    if (ImGui::Button("-5秒")) SeekTo(GetNowMs() - SEEK_STEP_MS);
    ImGui::SameLine();
    if (ImGui::Button("+5秒")) SeekTo(GetNowMs() + SEEK_STEP_MS);

    ImGui::TextUnformatted("速さ");
    for (int i = 0; i < static_cast<int>(std::size(SPEEDS)); ++i)
    {
        ImGui::SameLine();
        char label[16];
        snprintf(label, sizeof(label), "%.2gx##Speed", SPEEDS[i]);
        if (ImGui::RadioButton(label, m_speedIndex == i)) m_speedIndex = i;
    }

    if (m_isCarParamsMismatch)
    {
        ImGui::TextColored(ImVec4(1.0f, 0.6f, 0.0f, 1.0f), "記録した時と車の性能が違います（物理の予想が記録した時と変わります）");
    }
}

void ReplayScene::DrawCameraTab()
{
    // ---- 見る車 ----
    ImGui::SeparatorText("見る車");
    if (ImGui::RadioButton("自車##Watch", m_cameraIndex == 0)) m_cameraIndex = 0;
    const std::vector<uint8_t>& remoteIds = m_receiver.GetCarIds();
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

    // ---- 表示 ----
    ImGui::SeparatorText("表示");
    if (!m_sentAsArrivals.empty())
    {
        ImGui::Checkbox("相手の画面での自車を表示", &m_showSeenLocalCar);
        ImGui::TextDisabled("濃い車が本当の自車、薄い車が相手の画面に映っていた自車です");
    }
    ImGui::Checkbox("他車の、届いたままの位置を表示（ゴースト）", &m_showGhost);
    ImGui::TextDisabled("他車は、一番薄い車が届いたままの位置（過去）、濃い車がデッドレコニングで予想した今の位置です");

    // ---- 比べる用：補間 ----
    ImGui::SeparatorText("比べる：補間で描くと");
    ImGui::Checkbox("補間で描いた他車を表示", &m_showInterpolated);
    ImGui::TextDisabled("少し薄い車が、届いた位置の間を過去の時刻で補間した位置です（予想しないので外れないが、いつも遅れる）");

    ImGui::PushItemWidth(ImGui::GetContentRegionAvail().x * 0.55f);
    ImGui::SliderInt("補間の余裕 (ms)", &m_interpolationBufferMs, 0, MAX_INTERPOLATION_BUFFER_MS);
    ImGui::PopItemWidth();
    ImGui::TextDisabled("小さくすると今に近づくが、次のパケットが間に合わず止まって待つ回数が増えます（送る間隔は約 33ms）");
}

void ReplayScene::DrawPredictionTab()
{
    ImGui::TextDisabled("巻き戻すと、ずれの計測が重なります。測る時は最初から通して再生してください");

    // 他車の予想（本編と同じ設定画面。切り替えると、同じ通信のまま見え方が変わる）
    if (ImGui::CollapsingHeader("他車", ImGuiTreeNodeFlags_DefaultOpen))
    {
        ImGui::PushID("RemoteCars");
        m_remoteCars.DrawDebugGUI();
        ImGui::PopID();
    }

    // 相手の画面での自車の予想（相手が使っていた方式に合わせる）
    if (!m_sentAsArrivals.empty() && ImGui::CollapsingHeader("相手の画面での自車"))
    {
        ImGui::PushID("SeenLocalCar");
        m_seenLocalCar.DrawDebugGUI();
        ImGui::PopID();
    }
}

void ReplayScene::DrawNetworkTab()
{
    // ---- 他車 ----
    ImGui::SeparatorText("他車（届いたパケットに足す）");
    ImGui::TextDisabled("記録は本物の回線で届いたままです。ここで足した分だけ悪くなります");
    ImGui::PushID("RemoteNetwork");
    m_receiver.DrawGUI();
    ImGui::PopID();

    // ---- 相手の画面での自車 ----
    if (m_sentAsArrivals.empty()) return;

    ImGui::Spacing();
    ImGui::SeparatorText("相手の画面での自車（送ったパケットに足す）");

    int baseDelayMs = m_sentReceiver.GetBaseDelayMs();
    ImGui::PushItemWidth(ImGui::GetContentRegionAvail().x * 0.55f);
    if (ImGui::SliderInt("相手に届くまでの時間 (ms)", &baseDelayMs, 0, MAX_SENT_DELAY_MS))
    {
        m_sentReceiver.SetBaseDelayMs(baseDelayMs);
    }
    ImGui::PopItemWidth();
    ImGui::TextDisabled("記録した RTT は %u ms です。相手の回線は分からないので、自分の RTT と同じくらいとみなした目安です（変えたら、最初から再生すると全体に効きます）",
        m_data.rttMs);

    ImGui::PushID("SentNetwork");
    m_sentReceiver.DrawGUI();
    ImGui::PopID();
}

void ReplayScene::DrawItemTab()
{
    // 「見る」を押されたら、その場面の少し前から一番遅い速さで再生する
    if (const std::optional<int32_t> jumpMs = m_items.DrawGUI(GetNowMs()))
    {
        SeekTo(*jumpMs);
        m_speedIndex = 0;
        m_isPaused = false;
    }
}