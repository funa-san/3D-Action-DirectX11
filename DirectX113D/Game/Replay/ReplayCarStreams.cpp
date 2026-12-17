#include "Game/Replay/ReplayCarStreams.h"
#include "Domain/Car/CarPhysics.h"
#include "Engine/Core/FixedStepTimer.h"

#include <imgui.h>

void ReplayCarStreams::Init(ID3D11Device* device, const ReplayData& data, float carScale, const CarPartsTransforms& carParts)
{
    m_pDevice = device;
    m_carScale = carScale;
    m_carParts = carParts;
    m_myClientId = data.myClientId;
    m_goServerMs = data.goServerMs;
    m_rttMs = data.rttMs;

    // 予想に使う車の性能（本編と同じファイルを読む。他車も、相手の画面での自車も同じ値で予想する）
    CarPhysicsParams carParams;
    CarPhysics::LoadParams(CarPhysics::CONFIG_PATH, carParams);
    m_remoteCars.SetCarParams(carParams);
    m_seenLocalCar.SetCarParams(carParams);

    // 記録した時と性能が違うと、物理の予想は記録した時と同じ動きにならない（再生はできるので、知らせるだけ）
    m_isCarParamsMismatch = (CarPhysics::HashParams(carParams) != data.carParamsHash);

    // 他車：届いたパケットを、本物の回線で届いた時刻のまま流す
    m_receiver.Init(data.packets, data.goServerMs);

    // 相手の画面での自車：送ったパケットを、送った時刻に出発させ、相手に届くまでの時間だけ遅らせて流す
    // 相手の回線は分からないので、届くまでの時間は自分の RTT（自分→サーバー と サーバー→相手 が同じくらいとみなす）を目安にする
    m_sentAsArrivals.clear();
    m_sentAsArrivals.reserve(data.sentPackets.size());
    for (const ReplaySentPacket& sent : data.sentPackets)
    {
        m_sentAsArrivals.push_back({ sent.sentMs, sent.packet });
    }
    m_sentReceiver.Init(m_sentAsArrivals, data.goServerMs);
    m_sentReceiver.SetBaseDelayMs(static_cast<int>(data.rttMs));

    // 送ったパケットが無い記録（ソロのレース）では出さない
    m_showSeenLocalCar = !m_sentAsArrivals.empty();
}

void ReplayCarStreams::Receive(int32_t nowMs)
{
    // 他車：記録したパケットを本編と同じ受信の処理に流し、届いた状態を本編と同じ他車の処理に渡す
    m_arrivedStates.clear();
    m_receiver.Receive(nowMs, m_arrivedStates);
    m_remoteCars.ApplyStates(m_arrivedStates, m_receiver.GetConditions(), m_pDevice, m_carScale, m_carParts);

    // 比べる用：同じ届いた状態を、補間の方にも渡す（入力は同じで、描き方だけが違う）
    for (const RemoteCarState& state : m_arrivedStates)
    {
        m_interpolators[state.clientId].AddSnapshot(state);
    }

    // 相手の画面での自車：送ったパケットを、相手と同じ受信と予想の処理に流す
    m_arrivedStates.clear();
    m_sentReceiver.Receive(nowMs, m_arrivedStates);
    m_seenLocalCar.ApplyStates(m_arrivedStates, m_sentReceiver.GetConditions(), m_pDevice, m_carScale, m_carParts);
}

void ReplayCarStreams::Restart()
{
    m_receiver.Restart();
    m_remoteCars.Clear();
    m_sentReceiver.Restart();
    m_seenLocalCar.Clear();
    m_interpolators.clear();
}

void ReplayCarStreams::UpdateDisplay(int32_t nowMs, float dt)
{
    m_remoteCars.UpdateDisplay(static_cast<uint32_t>(nowMs), dt);
    m_seenLocalCar.UpdateDisplay(static_cast<uint32_t>(nowMs), dt);

    // 補間も同じ「今 − 1ステップ」を基準にする（再生の時刻 + GOのサーバー時刻 = 記録した時のサーバー時刻）
    const uint32_t renderServerMs = static_cast<uint32_t>(nowMs - static_cast<int32_t>(FixedStepTimer::STEP_MS)) + m_goServerMs;
    for (auto& [id, interpolator] : m_interpolators)
    {
        interpolator.Update(renderServerMs, m_interpolationBufferMs);
    }
}

void ReplayCarStreams::DrawRemoteCars(ID3D11DeviceContext* context, DirectX::XMMATRIX view, DirectX::XMMATRIX proj)
{
    m_remoteCars.Draw(context, view, proj, m_showGhost);
}

void ReplayCarStreams::DrawComparisons(ID3D11DeviceContext* context, DirectX::XMMATRIX view, DirectX::XMMATRIX proj)
{
    // 補間で描いた他車（同じ車のモデルで、別の姿勢を半透明で描く）
    if (m_showInterpolated)
    {
        for (const auto& [id, car] : m_remoteCars.GetCars())
        {
            if (car.drive->IsTimeout() || car.drive->IsFinished()) continue;
            if (const std::optional<TransformData> pose = FindInterpolatedPose(id))
            {
                car.model->DrawPose(context, view, proj, *pose, INTERPOLATED_ALPHA);
            }
        }
    }

    // 相手の画面に映っていた自車
    if (m_showSeenLocalCar)
    {
        m_seenLocalCar.Draw(context, view, proj, false, SEEN_CAR_ALPHA);
    }
}

const RemoteCarDrive* ReplayCarStreams::FindRemoteCar(uint8_t id) const
{
    const auto& cars = m_remoteCars.GetCars();
    const auto it = cars.find(id);
    if (it == cars.end() || it->second.drive->IsTimeout()) return nullptr;
    return it->second.drive;
}

const RemoteCarDrive* ReplayCarStreams::FindSeenLocalCar() const
{
    if (!m_showSeenLocalCar) return nullptr;

    const auto& cars = m_seenLocalCar.GetCars();
    const auto it = cars.find(m_myClientId);
    if (it == cars.end() || it->second.drive->IsTimeout()) return nullptr;
    return it->second.drive;
}

const SnapshotInterpolator* ReplayCarStreams::FindInterpolator(uint8_t id) const
{
    const auto it = m_interpolators.find(id);
    return (it != m_interpolators.end()) ? &it->second : nullptr;
}

std::optional<TransformData> ReplayCarStreams::FindInterpolatedPose(uint8_t id) const
{
    const SnapshotInterpolator* interpolator = FindInterpolator(id);
    if (!interpolator || !interpolator->GetPose()) return std::nullopt;

    TransformData pose = *interpolator->GetPose();
    pose.scale = m_carScale;
    return pose;
}

void ReplayCarStreams::DrawDisplayGUI()
{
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

void ReplayCarStreams::DrawPredictionGUI()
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

void ReplayCarStreams::DrawNetworkGUI()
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
        m_rttMs);

    ImGui::PushID("SentNetwork");
    m_sentReceiver.DrawGUI();
    ImGui::PopID();
}