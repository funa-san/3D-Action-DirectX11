#include "Game/RemoteCar/RemoteCarManager.h"
#include "Game/Car/CarFactory.h"
#include "Engine/Core/FixedStepTimer.h"

#include <algorithm>
#include <cmath>
#include <imgui.h>

void RemoteCarManager::SetCarParams(const CarPhysicsParams& params)
{
    m_carParams = params;
    m_predictionMeter.SetCarParams(params);

    // 作成済みの車にも配る（表示と計測で同じ値を使う）
    for (auto& [id, car] : m_cars)
    {
        car.drive->SetCarParams(params);
    }
}

void RemoteCarManager::ApplyStates(const std::vector<RemoteCarState>& states, const PredictionErrorMeter::Conditions& conditions,
    ID3D11Device* device, float allScale, const CarPartsTransforms& parts)
{
    for (const RemoteCarState& state : states)
    {
        // 先読みの誤差を測る（サーバー時刻で比べるので、時計が合ってからだけ）
        if (state.isClockSynced)
        {
            m_predictionMeter.OnPacket(state.clientId, state.motion, state.stateServerMs, state.receivedServerMs, conditions);
        }

        RemoteCarDrive& drive = FindOrCreateCar(state.clientId, device, allScale, parts);
        drive.ApplyState(state, state.receivedLocalMs);
    }
}

void RemoteCarManager::RemoveCarsNotIn(const std::vector<uint8_t>& players)
{
    for (auto it = m_cars.begin(); it != m_cars.end();)
    {
        const uint8_t id = it->first;
        if (std::find(players.begin(), players.end(), id) != players.end())
        {
            ++it;
            continue;
        }

        m_predictionMeter.RemoveCar(id);
        it = m_cars.erase(it);
    }
}

void RemoteCarManager::UpdateDisplay(uint32_t frameNowMs, float dt)
{
    // 自車は補間で、いつもちょうど1ステップ前を描いている。他車を「今」で描くと、
    // 並んで走っていても他車だけ「速さ × 1ステップ」前に見える（最高速で約57.5＝車長の約1/5）
    const uint32_t displayMs = m_isAlignedWithLocalCar
        ? FixedStepTimer::GetRenderTimeMs(frameNowMs)
        : frameNowMs;
    m_displayMs = displayMs;

    for (auto& [id, car] : m_cars)
    {
        // 動かす部品が描く時刻の姿勢を決めてから、見た目の部品がタイヤを動かす
        car.drive->UpdateDisplay(displayMs);
        car.object->Update(dt);
    }
}

void RemoteCarManager::Draw(ID3D11DeviceContext* context, DirectX::XMMATRIX view, DirectX::XMMATRIX proj, bool showGhost, float carAlpha,
    std::optional<uint8_t> skipId)
{
    for (auto& [id, car] : m_cars)
    {
        // 通信が途絶えた車は描かない
        if (car.drive->IsTimeout() || id == skipId) continue;

        // 届いたままの位置（遅延ぶん後ろに見える）を半透明で描く
        if (showGhost && !car.drive->IsFinished())
        {
            car.model->DrawPose(context, view, proj, car.drive->GetReceivedPose(), GHOST_ALPHA);
        }

        car.model->SetAlpha(car.drive->IsFinished() ? (std::min)(FINISHED_ALPHA, carAlpha) : carAlpha);
        car.object->Draw(context, view, proj);
    }
}

float RemoteCarManager::GetNearestDistance(float posX, float posZ) const
{
    float nearest = 1.0e9f;
    for (const auto& [id, car] : m_cars)
    {
        nearest = (std::min)(nearest, std::hypot(car.drive->GetPosX() - posX, car.drive->GetPosZ() - posZ));
    }
    return nearest;
}

void RemoteCarManager::Clear()
{
    m_cars.clear();

    // 計測の履歴はレースごとに捨てる（集計はリセットするまで残す）
    m_predictionMeter.ClearHistory();
}

void RemoteCarManager::SetPredictionMode(RemotePrediction::Mode mode)
{
    // これから現れる車も、今いる車も同じ方式にする
    m_predictionMode = mode;
    for (auto& [id, car] : m_cars)
    {
        car.drive->SetPredictionMode(mode);
    }
}

void RemoteCarManager::DrawDebugGUI()
{
    // ---- 他車の表示に使う先読み ----
    // 同じ回線の条件のまま切り替えて、見え方の違いを確かめる（動画での比較用）
    ImGui::Spacing();
    ImGui::SeparatorText("他車の表示に使う先読み");

    RemotePrediction::Mode selected = m_predictionMode;
    if (ImGui::RadioButton("なし##DisplayPrediction", selected == RemotePrediction::Mode::None))
    {
        selected = RemotePrediction::Mode::None;
    }
    ImGui::SameLine();
    if (ImGui::RadioButton("直線##DisplayPrediction", selected == RemotePrediction::Mode::Linear))
    {
        selected = RemotePrediction::Mode::Linear;
    }
    ImGui::SameLine();
    if (ImGui::RadioButton("円弧（進む向き）##DisplayPrediction", selected == RemotePrediction::Mode::ArcCourse))
    {
        selected = RemotePrediction::Mode::ArcCourse;
    }
    ImGui::SameLine();
    if (ImGui::RadioButton("物理（操作つき）##DisplayPrediction", selected == RemotePrediction::Mode::Physics))
    {
        selected = RemotePrediction::Mode::Physics;
    }
    ImGui::TextDisabled("人工遅延を 200ms 以上にして切り替えると違いが分かります（レース中は F3 の見比べでも切り替えられます）");

    if (selected != m_predictionMode) SetPredictionMode(selected);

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

RemoteCarDrive& RemoteCarManager::FindOrCreateCar(uint8_t id, ID3D11Device* device, float allScale, const CarPartsTransforms& parts)
{
    const auto it = m_cars.find(id);
    if (it != m_cars.end()) return *it->second.drive;

    // 動かす部品（届いた状態で動かす）はここで決め、見た目の部品は CarFactory が付ける
    RemoteCar car;
    car.object = CarFactory::CreateDrivenCar<RemoteCarDrive>(device, parts, id, allScale, m_carParams, m_predictionMode);
    car.drive = car.object->GetComponent<RemoteCarDrive>();
    car.model = car.object->GetComponent<CarModelComponent>();

    return *m_cars.emplace(id, std::move(car)).first->second.drive;
}