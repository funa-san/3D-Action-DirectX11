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
#include "ItemSlot.h"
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
    /// 車の長さ（ずれを「車何台分」で見せるのに使う）
    constexpr float CAR_LENGTH = CarController::CAR_HALF_LENGTH * 2.0f;

    /// これより遅い時は、進む向きではなく車の向きを使う（1/60秒あたり。止まっている時は進む向きが決まらない）
    constexpr float MIN_COURSE_SPEED = 0.5f;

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
    InitItems();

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

void ReplayScene::InitItems()
{
    // 箱は本編と同じ置き場所に置く（見え方は毎フレーム、記録した出来事から決める）
    m_itemBoxes.Init(m_pDevice, m_stageManager);

    // 出来事を、タブに並べる文にする（自分が触れた時刻を覚えておき、確定までにかかった時間を出す）
    std::array<std::optional<int32_t>, ITEM_BOX_COUNT> touchMs{};
    m_itemRows.clear();
    m_itemRows.reserve(m_data.itemEvents.size());
    for (const ReplayItemEvent& itemEvent : m_data.itemEvents)
    {
        const int boxId = static_cast<int>(itemEvent.boxId);
        char text[160];
        if (itemEvent.type == ReplayItemEventType::Touch)
        {
            touchMs[itemEvent.boxId] = itemEvent.timeMs;
            snprintf(text, sizeof(text), "箱 %d に触れた（自分）", boxId);
        }
        else if (itemEvent.winnerId == NO_ITEM_WINNER)
        {
            snprintf(text, sizeof(text), "箱 %d：受け付けられなかった", boxId);
        }
        else if (itemEvent.winnerId == m_data.myClientId && touchMs[itemEvent.boxId])
        {
            snprintf(text, sizeof(text), "箱 %d：自分が取った（触れてから %d ms で確定）",
                boxId, itemEvent.timeMs - *touchMs[itemEvent.boxId]);
        }
        else if (itemEvent.winnerId == m_data.myClientId)
        {
            snprintf(text, sizeof(text), "箱 %d：自分が取った", boxId);
        }
        else
        {
            snprintf(text, sizeof(text), "箱 %d：ID %d が取った", boxId, static_cast<int>(itemEvent.winnerId));
        }

        ItemEventRow row;
        row.timeMs = itemEvent.timeMs;
        row.text = text;

        if (itemEvent.type == ReplayItemEventType::Result)
        {
            touchMs[itemEvent.boxId].reset();

            // 届いた順なら別の人が取っていた（時刻で決めた効果が出た場面）
            if (itemEvent.winnerId != NO_ITEM_WINNER && itemEvent.firstArrivedId != NO_ITEM_WINNER &&
                itemEvent.firstArrivedId != itemEvent.winnerId)
            {
                char note[64];
                snprintf(note, sizeof(note), "　届いた順なら ID %d", static_cast<int>(itemEvent.firstArrivedId));
                row.text += note;
                row.isDecidedByTime = true;
            }
        }
        m_itemRows.push_back(std::move(row));
    }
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
    RecordGapHistory();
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
    if (Input::GetKeyTrigger('C') || Input::GetButtonTrigger(XINPUT_Y))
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
    UpdateItemBoxes(nowMs);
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

void ReplayScene::UpdateItemBoxes(int32_t nowMs)
{
    // 全部の箱を出した状態から、今までの出来事を順に当てる（ゲームの時と同じ見え方になる）
    m_itemBoxes.Reset();
    std::array<std::optional<int32_t>, ITEM_BOX_COUNT> pendingSinceMs{};
    for (const ReplayItemEvent& itemEvent : m_data.itemEvents)
    {
        if (itemEvent.timeMs > nowMs) continue;

        if (itemEvent.type == ReplayItemEventType::Touch)
        {
            m_itemBoxes.MarkPending(itemEvent.boxId);
            pendingSinceMs[itemEvent.boxId] = itemEvent.timeMs;
            continue;
        }

        pendingSinceMs[itemEvent.boxId].reset();
        if (itemEvent.winnerId == NO_ITEM_WINNER)
        {
            m_itemBoxes.MarkAvailable(itemEvent.boxId);
        }
        else
        {
            m_itemBoxes.MarkTaken(itemEvent.boxId, static_cast<uint32_t>(itemEvent.respawnMs));
        }
    }

    // ゲームの時と同じく、結果が来ないまま時間切れになった箱は出し直す
    for (uint8_t boxId = 0; boxId < ITEM_BOX_COUNT; ++boxId)
    {
        if (pendingSinceMs[boxId] && nowMs - *pendingSinceMs[boxId] >= static_cast<int32_t>(ItemSlot::CLAIM_TIMEOUT_MS))
        {
            m_itemBoxes.MarkAvailable(boxId);
        }
    }

    // 戻る時刻が来た箱を出す（GO からの時刻を、そのまま時計の値として使う。比べるのは差なので負でもいい）
    m_itemBoxes.Update(static_cast<uint32_t>(nowMs));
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

void ReplayScene::RecordGapHistory()
{
    // 時間が進んでいる間だけ足す（一時停止中に同じ値が並ばないように）
    if (m_isPaused) return;

    const std::optional<CarGap> gap = MeasureCarGap();
    m_gapHistory[m_gapHistoryOffset] = gap ? gap->forward : 0.0f;
    m_gapHistoryOffset = (m_gapHistoryOffset + 1) % GAP_HISTORY_SIZE;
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
    m_gapHistory.fill(0.0f);
    m_gapHistoryOffset = 0;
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
        subject.courseDeg = ToCourseDeg(drive->GetVelX(), drive->GetVelZ(), drive->GetRotY());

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
    subject.courseDeg = ToCourseDeg(frame.velX, frame.velZ, frame.rotY);

    // 相手の画面での自車も画面に入れる
    if (const RemoteCarDrive* seen = FindSeenLocalCar())
    {
        subject.hasGhost = true;
        subject.ghostPosition = seen->GetOwner()->GetPos();
    }
    return subject;
}

std::optional<ReplayScene::CarGap> ReplayScene::MeasureCarGap() const
{
    // 2つの位置の差を、進む向きと横に分ける
    const auto split = [](float dx, float dz, float courseDeg, CarGap& gap)
        {
            const float courseRad = DirectX::XMConvertToRadians(courseDeg);
            gap.forward = dx * std::sin(courseRad) + dz * std::cos(courseRad);
            gap.side = dx * std::cos(courseRad) - dz * std::sin(courseRad);
        };

    // 他車：届いたままの位置から、予想した位置まで
    if (const RemoteCarDrive* drive = FindWatchedRemoteCar())
    {
        const TransformData ghost = drive->GetReceivedPose();
        const float courseDeg = ToCourseDeg(drive->GetVelX(), drive->GetVelZ(), drive->GetRotY());
        CarGap gap;
        gap.isLocalCar = false;
        gap.clientId = drive->GetId();
        gap.ageMs = drive->GetLastPacketAgeMs();
        split(drive->GetPosX() - ghost.posX, drive->GetPosZ() - ghost.posZ, courseDeg, gap);

        // 補間で描いた位置が、予想した位置からどれだけ後ろにあるか（補間は予想しない分、いつも過去になる）
        if (const std::optional<TransformData> interpolated = FindInterpolatedPose(gap.clientId))
        {
            CarGap interpolatedGap;
            split(interpolated->posX - drive->GetPosX(), interpolated->posZ - drive->GetPosZ(), courseDeg, interpolatedGap);
            gap.interpolatedForward = interpolatedGap.forward;
        }
        return gap;
    }

    // 自車：本当の位置（記録）から、相手の画面に映っていた位置まで
    if (m_cameraIndex == 0)
    {
        const RemoteCarDrive* seen = FindSeenLocalCar();
        if (!seen) return std::nullopt;

        const ReplayCarFrame frame = m_localDrive->GetDisplayedFrame();
        CarGap gap;
        gap.isLocalCar = true;
        gap.clientId = m_data.myClientId;
        gap.ageMs = seen->GetLastPacketAgeMs();
        split(seen->GetPosX() - frame.posX, seen->GetPosZ() - frame.posZ,
            ToCourseDeg(frame.velX, frame.velZ, frame.rotY), gap);
        return gap;
    }
    return std::nullopt;
}

float ReplayScene::ToCourseDeg(float velX, float velZ, float yawDeg)
{
    if (std::hypot(velX, velZ) < MIN_COURSE_SPEED) return yawDeg;

    // 向き 0 度で +Z（車の物理と同じ決まり）
    return DirectX::XMConvertToDegrees(std::atan2(velX, velZ));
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
    if (m_showItemBoxes)
    {
        m_itemBoxes.Draw(context, m_view, m_proj, static_cast<uint32_t>(GetNowMs()));
    }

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
    m_editorPanels.DrawBottomPanel("ずれの確認", [this] { DrawGapMonitor(); });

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
    ImGui::Checkbox("アイテムの箱を表示", &m_showItemBoxes);

    if (m_itemRows.empty())
    {
        ImGui::TextDisabled("この記録にはアイテムの取り合いがありません");
        return;
    }

    // ---- まとめ ----
    int myTakeCount = 0;
    int decidedByTimeCount = 0;
    for (const ReplayItemEvent& itemEvent : m_data.itemEvents)
    {
        if (itemEvent.type != ReplayItemEventType::Result) continue;
        if (itemEvent.winnerId == m_data.myClientId) ++myTakeCount;
        if (itemEvent.winnerId != NO_ITEM_WINNER && itemEvent.firstArrivedId != NO_ITEM_WINNER &&
            itemEvent.firstArrivedId != itemEvent.winnerId)
        {
            ++decidedByTimeCount;
        }
    }
    ImGui::Text("自分が取った %d 回　／　届いた順と違う人が取った %d 回", myTakeCount, decidedByTimeCount);

    // ---- 出来事 ----
    ImGui::SeparatorText("出来事（時刻は GO から）");
    ImGui::TextDisabled("「見る」で、その%d秒前から 0.25x で再生します。黄色は、届いた順ならほかの人が取っていた場面です",
        static_cast<int>(ITEM_JUMP_BEFORE_MS / 1000));

    const int32_t nowMs = GetNowMs();
    const ImVec4 yellow(1.0f, 0.85f, 0.2f, 1.0f);
    for (int i = 0; i < static_cast<int>(m_itemRows.size()); ++i)
    {
        const ItemEventRow& row = m_itemRows[i];
        ImGui::PushID(i);
        if (ImGui::SmallButton("見る"))
        {
            SeekTo(row.timeMs - ITEM_JUMP_BEFORE_MS);
            m_speedIndex = 0;
            m_isPaused = false;
        }
        ImGui::SameLine();

        // まだ来ていない出来事は薄く出す（今どこまで進んだかが分かるように）
        const ImVec4 color = row.isDecidedByTime ? yellow
            : ImGui::GetStyleColorVec4(row.timeMs <= nowMs ? ImGuiCol_Text : ImGuiCol_TextDisabled);
        ImGui::TextColored(color, "%.2f 秒　%s", static_cast<float>(row.timeMs) / 1000.0f, row.text.c_str());
        ImGui::PopID();
    }
}

void ReplayScene::DrawGapMonitor()
{
    const std::optional<CarGap> gap = MeasureCarGap();
    if (!gap)
    {
        ImGui::TextDisabled("自車を見ると「本当の位置と、相手の画面に映っていた位置」、他車を見ると「届いた位置と、予想した位置」のずれが出ます（Tab / X で切り替え）");
        return;
    }

    if (gap->isLocalCar)
    {
        // 相手の画面での自車が、本当の自車からどれだけずれて見えていたか（相手が見ていた、回線のせいのずれ）
        ImGui::Text("自車（ID %d）　相手の画面でのずれ：前後 %+.0f（車 %+.2f 台分）　横 %+.0f　／　届いた時の遅れ %u ms",
            static_cast<int>(gap->clientId), gap->forward, gap->forward / CAR_LENGTH, gap->side, gap->ageMs);
    }
    else
    {
        // 予想で前へ進めた距離が、遅れを取り戻した量（速さ × 遅れ）になっているかを見る
        ImGui::Text("ID %d　予想で進めた距離：前へ %.0f（車 %.2f 台分）　横へ %+.0f　／　届いた時の遅れ %u ms",
            static_cast<int>(gap->clientId), gap->forward, gap->forward / CAR_LENGTH, gap->side, gap->ageMs);

        // 補間で描いた場合は、予想した位置よりどれだけ後ろか（＝デッドレコニングで取り戻している量）
        const auto it = m_interpolators.find(gap->clientId);
        if (gap->interpolatedForward && it != m_interpolators.end())
        {
            ImGui::Text("補間で描くと：予想した位置より %+.0f（車 %+.2f 台分）　／　補間の遅れ %.0f ms　止まって待った回数 %d",
                *gap->interpolatedForward, *gap->interpolatedForward / CAR_LENGTH,
                it->second.GetSmoothedAgeMs() + static_cast<float>(m_interpolationBufferMs), it->second.GetStarvedCount());
        }
    }

    // グラフの高さは、車1台分か、履歴の最大の大きい方にそろえる（小さいずれも見えるように）
    float maxGap = CAR_LENGTH;
    for (const float value : m_gapHistory)
    {
        maxGap = (std::max)(maxGap, std::abs(value));
    }

    char overlay[64];
    snprintf(overlay, sizeof(overlay), "前後のずれ（直近5秒、上端 %.0f）", maxGap);

    // 下のパネルの残りの高さいっぱいに描く（狭い時も、つぶれないよう最低限の高さは取る）
    constexpr float MIN_GRAPH_HEIGHT = 40.0f;
    const float graphHeight = (std::max)(ImGui::GetContentRegionAvail().y, MIN_GRAPH_HEIGHT);
    ImGui::PlotLines("##CarGap", m_gapHistory.data(), GAP_HISTORY_SIZE, m_gapHistoryOffset,
        overlay, -maxGap, maxGap, ImVec2(-1.0f, graphHeight));
}