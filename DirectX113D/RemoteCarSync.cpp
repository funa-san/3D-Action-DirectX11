#include "RemoteCarSync.h"
#include "NetworkClock.h"

#include <imgui.h>

void RemoteCarSync::SetCarParams(const CarPhysicsParams& params)
{
    m_carParams = params;
    m_predictionMeter.SetCarParams(params);

    // 作成済みの車にも配る（表示と計測で同じ値を使う）
    for (auto& [id, car] : m_cars)
    {
        car->SetCarParams(params);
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

        // 後から送ったものが先に反映されていたら、この古いパケットは捨てる（同じものが2回届いた時も）
        // 回線での入れ替わりも揺れの再現による入れ替わりも、新旧の判定はここだけで行う
        // （反映すると、車が一瞬過去の位置へ戻ってしまう）
        const auto it = m_cars.find(id);
        if (it != m_cars.end() && !it->second->IsNewerThanLatest(packet.sequence))
        {
            ++m_stalePacketCount;
            continue;
        }

        // 先読みの誤差を測る（サーバー時刻で比べるので、時計が合ってからだけ）
        if (clockSync.IsSynced())
        {
            m_predictionMeter.OnPacket(id, RemotePrediction::FromPacket(packet), packet.sendTimeMs, nowServerMs, conditions);
        }

        NetworkCar& car = FindOrCreateCar(id, device, allScale, parts);
        car.UpdateFromPacket(packet, GetPacketAgeMs(packet, clockSync, nowServerMs), nowLocalMs);
    }
}

void RemoteCarSync::Update(float dt)
{
    const uint32_t nowLocalMs = NetworkClock::NowMs();

    for (auto& [id, car] : m_cars)
    {
        car->Update(dt, nowLocalMs);
    }
}

void RemoteCarSync::Draw(ID3D11DeviceContext* context, DirectX::XMMATRIX view, DirectX::XMMATRIX proj, bool showGhost)
{
    for (auto& [id, car] : m_cars)
    {
        if (showGhost) car->DrawGhost(context, view, proj);
        car->Draw(context, view, proj);
    }
}

void RemoteCarSync::RemoveCar(uint8_t id)
{
    m_cars.erase(id);
    m_predictionMeter.RemoveCar(id);
}

void RemoteCarSync::Clear()
{
    m_cars.clear();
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
            car->SetPredictionMode(m_predictionMode);
        }
    }

    // 遅延の揺れを入れると増える（揺れが 0 の時に増えたら、本物の回線で順番が入れ替わっている）
    ImGui::Text("遅れて届き、捨てた古いパケット: %d", m_stalePacketCount);

    // 他車の先読みがどれだけ外れたか
    m_predictionMeter.DrawDebugGUI();
}

NetworkCar& RemoteCarSync::FindOrCreateCar(uint8_t id, ID3D11Device* device, float allScale, const CarPartsTransforms& parts)
{
    const auto it = m_cars.find(id);
    if (it != m_cars.end()) return *it->second;

    auto car = std::make_unique<NetworkCar>();
    car->Init(device, id, allScale,
        parts.body, parts.wheelFL, parts.wheelFR, parts.wheelRL, parts.wheelRR);
    car->SetPredictionMode(m_predictionMode);
    car->SetCarParams(m_carParams);

    return *m_cars.emplace(id, std::move(car)).first->second;
}

uint32_t RemoteCarSync::GetPacketAgeMs(const PacketCarUpdate& packet, const ClockSync& clockSync, uint32_t nowServerMs)
{
    if (!clockSync.IsSynced()) return 0;

    // 相手の時計がずれていると、未来の時刻（引き算で巨大な値）や極端に古い時刻になる
    // その場合は先読みしない（車が飛ぶより、少し遅れて見える方が安全）
    const uint32_t ageMs = nowServerMs - packet.sendTimeMs;
    return (ageMs <= MAX_TRUSTED_PACKET_AGE_MS) ? ageMs : 0;
}