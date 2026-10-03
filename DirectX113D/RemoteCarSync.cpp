#include "RemoteCarSync.h"
#include "CarFactory.h"
#include "FixedStepTimer.h"
#include "NetworkClock.h"

#include <cmath>
#include <imgui.h>

void RemoteCarSync::SetCarParams(const CarPhysicsParams& params)
{
    m_carParams = params;
    m_predictionMeter.SetCarParams(params);

    // 作成済みの車にも配る（表示と計測で同じ値を使う）
    for (auto& [id, car] : m_cars)
    {
        car.drive->SetCarParams(params);
    }
}

void RemoteCarSync::Enqueue(const PacketCarUpdate& packet, std::chrono::steady_clock::time_point releaseTime)
{
    // 届いた順の番号も付ける（反映時刻が同じなら、届いた順に反映する）
    m_delayedPackets.push({ packet, releaseTime, m_nextArrivalOrder++ });
}

void RemoteCarSync::ApplyDuePackets(const ClockSync& clockSync, const LobbyRoom& room,
    const PredictionErrorMeter::Conditions& conditions,
    ID3D11Device* device, float allScale, const CarPartsTransforms& parts)
{
    const auto now = std::chrono::steady_clock::now();
    const uint32_t nowLocalMs = NetworkClock::NowMs();
    const uint32_t nowServerMs = clockSync.ToServerMs(nowLocalMs);

    while (!m_delayedPackets.empty() && m_delayedPackets.top().releaseTime <= now)
    {
        const PacketCarUpdate packet = m_delayedPackets.top().packet;
        m_delayedPackets.pop();

        const uint8_t id = packet.header.clientId;

        // 退出した人の古い座標で車が復活しないよう、部屋にいないIDは無視する
        if (!room.Contains(id)) continue;

        // 後から送ったものが先に反映されていたら、この古いパケットは捨てる
        if (!IsNewerThanLatest(id, packet.sequence))
        {
            ++m_stalePacketCount;
            continue;
        }
        m_latestSequences[id] = packet.sequence;

        // ゲームの型に直す（ここから先はパケットの形を知らない）
        const RemoteCarState state = ToRemoteCarState(packet, clockSync, nowServerMs);

        // 先読みの誤差を測る（サーバー時刻で比べるので、時計が合ってからだけ）
        if (state.isClockSynced)
        {
            m_predictionMeter.OnPacket(id, state.motion, state.stateServerMs, state.receivedServerMs, conditions);
        }

        RemoteCarDrive& drive = FindOrCreateCar(id, device, allScale, parts);
        drive.ApplyState(state, nowLocalMs);
    }
}

void RemoteCarSync::UpdateDisplay(uint32_t frameNowMs)
{
    // 自車は補間で、いつもちょうど1ステップ前を描いている。他車を「今」で描くと、
    // 並んで走っていても他車だけ「速さ × 1ステップ」前に見える（最高速で約57.5＝車長の約1/5）
    const uint32_t displayMs = m_isAlignedWithLocalCar
        ? FixedStepTimer::GetRenderTimeMs(frameNowMs)
        : frameNowMs;

    for (auto& [id, car] : m_cars)
    {
        // 動かす部品が描く時刻の姿勢を決めてから、見た目の部品がタイヤを動かす
        car.drive->UpdateDisplay(displayMs);
        car.object->Update();
    }
}

void RemoteCarSync::Draw(ID3D11DeviceContext* context, DirectX::XMMATRIX view, DirectX::XMMATRIX proj, bool showGhost)
{
    for (auto& [id, car] : m_cars)
    {
        // 通信が途絶えた車は描かない
        if (car.drive->IsTimeout()) continue;

        // 届いたままの位置（遅延ぶん後ろに見える）を半透明で描く
        if (showGhost && !car.drive->IsFinished())
        {
            car.model->DrawPose(context, view, proj, car.drive->GetReceivedPose(), GHOST_ALPHA);
        }

        car.model->SetAlpha(car.drive->IsFinished() ? FINISHED_ALPHA : 1.0f);
        car.object->Draw(context, view, proj);
    }
}

void RemoteCarSync::RemoveCar(uint8_t id)
{
    m_cars.erase(id);
    m_latestSequences.erase(id);
    m_predictionMeter.RemoveCar(id);
}

void RemoteCarSync::Clear()
{
    m_cars.clear();
    m_latestSequences.clear();
    m_delayedPackets = {};
    m_stalePacketCount = 0;

    // 計測の履歴はレースごとに捨てる（集計はリセットするまで残す）
    m_predictionMeter.ClearHistory();
}

void RemoteCarSync::DrawDebugGUI()
{
    // ---- 他車の表示に使う先読み ----
    // 同じ回線の条件のまま切り替えて、見え方の違いを確かめる（動画での比較用）
    ImGui::Spacing();
    ImGui::SeparatorText("他車の表示に使う先読み");

    bool isModeChanged = false;
    if (ImGui::RadioButton("直線##DisplayPrediction", m_predictionMode == RemotePrediction::Mode::Linear))
    {
        m_predictionMode = RemotePrediction::Mode::Linear;
        isModeChanged = true;
    }
    ImGui::SameLine();
    if (ImGui::RadioButton("円弧（進む向き）##DisplayPrediction", m_predictionMode == RemotePrediction::Mode::ArcCourse))
    {
        m_predictionMode = RemotePrediction::Mode::ArcCourse;
        isModeChanged = true;
    }
    ImGui::SameLine();
    if (ImGui::RadioButton("物理（操作つき）##DisplayPrediction", m_predictionMode == RemotePrediction::Mode::Physics))
    {
        m_predictionMode = RemotePrediction::Mode::Physics;
        isModeChanged = true;
    }
    ImGui::TextDisabled("人工遅延を 200ms 以上にして切り替えると違いが分かります");

    if (isModeChanged)
    {
        for (auto& [id, car] : m_cars)
        {
            car.drive->SetPredictionMode(m_predictionMode);
        }
    }

    // 遅延の揺れを入れると増える（揺れが 0 の時に増えたら、本物の回線で順番が入れ替わっている）
    ImGui::Text("遅れて届き、捨てた古いパケット: %d", m_stalePacketCount);

    // ---- 他車を描く時刻 ----
    // 走っている他車を見ながら切り替えると、他車が1ステップぶんの距離だけ前後に動く
    ImGui::Spacing();
    ImGui::SeparatorText("他車を描く時刻");
    ImGui::Checkbox("自車と同じ時刻で描く（今 − 1ステップ）", &m_isAlignedWithLocalCar);
    ImGui::TextDisabled("切ると「今」で描くので、他車だけ下の距離ぶん前に見えます");
    for (const auto& [id, car] : m_cars)
    {
        // 速度は 1/60秒あたりの移動量なので、そのまま1ステップぶんの距離になる
        const float stepDistance = std::hypot(car.drive->GetVelX(), car.drive->GetVelZ());
        ImGui::Text("ID %d: 1ステップぶんの距離 %.1f", static_cast<int>(id), stepDistance);
    }

    // 他車の先読みがどれだけ外れたか
    m_predictionMeter.DrawDebugGUI();
}

RemoteCarDrive& RemoteCarSync::FindOrCreateCar(uint8_t id, ID3D11Device* device, float allScale, const CarPartsTransforms& parts)
{
    const auto it = m_cars.find(id);
    if (it != m_cars.end()) return *it->second.drive;

    // 組み合わせ（受信して動かす部品＋見た目の部品）は CarFactory が決める
    RemoteCar car;
    car.object = CarFactory::CreateRemoteCar(device, id, allScale, parts, m_carParams, m_predictionMode);
    car.drive = car.object->GetComponent<RemoteCarDrive>();
    car.model = car.object->GetComponent<CarModelComponent>();

    return *m_cars.emplace(id, std::move(car)).first->second.drive;
}

bool RemoteCarSync::IsNewerThanLatest(uint8_t id, uint32_t sequence) const
{
    const auto it = m_latestSequences.find(id);
    if (it == m_latestSequences.end()) return true;

    // 連番が一周して 0 に戻っても正しく比べられるよう、符号付きの差で判定する
    return static_cast<int32_t>(sequence - it->second) > 0;
}

RemoteCarState RemoteCarSync::ToRemoteCarState(const PacketCarUpdate& packet, const ClockSync& clockSync, uint32_t nowServerMs)
{
    RemoteCarState state;
    state.clientId = packet.header.clientId;

    // 速度は 1/60秒あたりで届くので、秒あたりに直す
    state.motion.posX = packet.posX;
    state.motion.posY = packet.posY;
    state.motion.posZ = packet.posZ;
    state.motion.velX = packet.velX * RemotePrediction::FRAMES_PER_SEC;
    state.motion.velZ = packet.velZ * RemotePrediction::FRAMES_PER_SEC;
    state.motion.yawDeg = packet.rotY;

    // 操作は、送り手の CarPhysics に渡されたものと同じ形に戻す
    state.motion.input.accel = DecodeInputAxis(packet.accelInput);
    state.motion.input.turn = DecodeInputAxis(packet.turnInput);
    state.motion.input.handbrake = (packet.flags.isHandbrake == 1);
    state.motion.isOnRoad = (packet.flags.isOnRoad == 1);

    state.rotX = packet.rotX;
    state.rotZ = packet.rotZ;
    state.raceProgress = packet.raceProgress;
    state.isFinished = (packet.flags.isFinished == 1);

    state.stateServerMs = packet.sendTimeMs;
    state.receivedServerMs = nowServerMs;
    state.ageMs = GetPacketAgeMs(packet, clockSync, nowServerMs);
    state.isClockSynced = clockSync.IsSynced();
    return state;
}

uint32_t RemoteCarSync::GetPacketAgeMs(const PacketCarUpdate& packet, const ClockSync& clockSync, uint32_t nowServerMs)
{
    if (!clockSync.IsSynced()) return 0;

    // 相手の時計がずれていると、未来の時刻（引き算で巨大な値）や極端に古い時刻になる
    // その場合は先読みしない（車が飛ぶより、少し遅れて見える方が安全）
    const uint32_t ageMs = nowServerMs - packet.sendTimeMs;
    return (ageMs <= MAX_TRUSTED_PACKET_AGE_MS) ? ageMs : 0;
}