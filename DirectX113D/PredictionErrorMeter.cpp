#include "PredictionErrorMeter.h"
#include "CarController.h"

#include <imgui.h>
#include <algorithm>
#include <cmath>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>

namespace
{
    // ずれを「車何台分」で表すための車の大きさ
    constexpr float CAR_LENGTH = CarController::CAR_HALF_LENGTH * 2.0f;
    constexpr float CAR_WIDTH = CarController::CAR_HALF_WIDTH * 2.0f;

    /// @brief a が b と同時かそれより前か（32bitで一周する時刻なので差分で比べる）
    bool IsAtOrBefore(uint32_t a, uint32_t b)
    {
        return static_cast<int32_t>(a - b) <= 0;
    }

    /// @brief 今の日時をファイル名に使える文字列にする
    std::string MakeTimestamp()
    {
        const std::time_t now = std::time(nullptr);
        std::tm local{};
        localtime_s(&local, &now);

        std::ostringstream stream;
        stream << std::put_time(&local, "%Y%m%d_%H%M%S");
        return stream.str();
    }
}

// ============================================================
// 履歴
// ============================================================
void PredictionErrorMeter::History::Push(const Entry& entry)
{
    entries[next] = entry;
    next = (next + 1) % HISTORY_CAPACITY;
    if (count < HISTORY_CAPACITY) ++count;
}

const PredictionErrorMeter::Entry* PredictionErrorMeter::History::Newest() const
{
    if (count == 0) return nullptr;
    return &entries[(next - 1 + HISTORY_CAPACITY) % HISTORY_CAPACITY];
}

const PredictionErrorMeter::Entry* PredictionErrorMeter::History::FindLatestReceivedBy(uint32_t serverMs) const
{
    // 新しい方から見て、その時刻までに受け取っていた最初のものが「その瞬間の先読みの元」
    for (int i = 0; i < count; ++i)
    {
        const Entry& entry = entries[(next - 1 - i + HISTORY_CAPACITY * 2) % HISTORY_CAPACITY];
        if (IsAtOrBefore(entry.receivedServerMs, serverMs)) return &entry;
    }
    return nullptr;
}

// ============================================================
// 計測
// ============================================================
void PredictionErrorMeter::OnPacket(uint8_t clientId, const RemoteMotion& actual,
    uint32_t sendServerMs, uint32_t receivedServerMs, const Conditions& conditions)
{
    History& history = m_histories[clientId];

    // 旋回速度は、直前に届いたものとの差から求める（NetworkCar と同じ計算）
    Entry current;
    current.motion = actual;
    current.sendServerMs = sendServerMs;
    current.receivedServerMs = receivedServerMs;
    if (const Entry* previous = history.Newest())
    {
        current.motion.yawRateDeg = RemotePrediction::EstimateYawRateDeg(
            previous->motion.yawDeg, actual.yawDeg, sendServerMs - previous->sendServerMs);
    }

    // 本当にこの状態だった瞬間（送信時刻）に、画面の先読みの元になっていた状態を探す
    const Entry* basis = history.FindLatestReceivedBy(sendServerMs);
    if (basis != nullptr)
    {
        const uint32_t horizonMs = sendServerMs - basis->sendServerMs;
        const float speed = std::hypot(actual.velX, actual.velZ);

        if (horizonMs <= MAX_HORIZON_MS && speed >= MIN_SPEED)
        {
            // 画面と同じ関数で、その瞬間の位置を先読みする
            const RemoteMotion predicted = RemotePrediction::PredictLinear(
                basis->motion, static_cast<float>(horizonMs) / 1000.0f);

            // ずれを、本当の車の向きに対して前後と横に分ける
            const float dx = predicted.posX - actual.posX;
            const float dz = predicted.posZ - actual.posZ;
            const float yawRad = DirectX::XMConvertToRadians(actual.yawDeg);
            const float forwardX = std::sin(yawRad);
            const float forwardZ = std::cos(yawRad);

            Sample sample;
            sample.clientId = clientId;
            sample.sendServerMs = sendServerMs;
            sample.horizonMs = horizonMs;
            sample.speed = speed;
            sample.yawRateDeg = current.motion.yawRateDeg;
            sample.longitudinal = std::abs(dx * forwardX + dz * forwardZ);
            sample.lateral = std::abs(dx * forwardZ - dz * forwardX);
            sample.conditions = conditions;
            AddSample(sample);
        }
    }

    history.Push(current);
}

int PredictionErrorMeter::ClassifyMotion(float yawRateDeg)
{
    const float absRate = std::abs(yawRateDeg);
    if (absRate >= DRIFT_YAW_RATE_DEG) return 2;
    if (absRate >= CORNER_YAW_RATE_DEG) return 1;
    return 0;
}

void PredictionErrorMeter::AddSample(const Sample& sample)
{
    const int ageIndex = (std::min)(static_cast<int>(sample.horizonMs / AGE_BUCKET_MS), AGE_BUCKET_COUNT - 1);
    const int motionIndex = ClassifyMotion(sample.yawRateDeg);

    Bucket& bucket = m_buckets[ageIndex][motionIndex];
    bucket.count++;
    bucket.sumLongitudinal += sample.longitudinal;
    bucket.sumLateral += sample.lateral;
    bucket.maxLongitudinal = (std::max)(bucket.maxLongitudinal, sample.longitudinal);
    bucket.maxLateral = (std::max)(bucket.maxLateral, sample.lateral);

    // グラフには前後と横をまとめた距離を、車長で何台分かにして出す
    m_plot[m_plotOffset] = std::hypot(sample.longitudinal, sample.lateral) / CAR_LENGTH;
    m_plotOffset = (m_plotOffset + 1) % PLOT_SIZE;

    if (m_samples.size() < MAX_SAMPLES) m_samples.push_back(sample);
}

void PredictionErrorMeter::ResetStats()
{
    m_buckets = {};
    m_samples.clear();
    m_plot.fill(0.0f);
    m_plotOffset = 0;
    m_saveMessage.clear();
}

// ============================================================
// 出力
// ============================================================
bool PredictionErrorMeter::SaveCsv(const std::string& path) const
{
    std::ofstream file(path);
    if (!file.is_open()) return false;

    // 列名は英語にする（日本語はExcelで文字化けしやすいため）
    file << "predictor,client_id,send_time_ms,horizon_ms,speed,yaw_rate_deg,motion,"
        << "error_longitudinal,error_lateral,error_longitudinal_car_lengths,error_lateral_car_widths,"
        << "sim_latency_ms,sim_drop_rate\n";

    for (const Sample& sample : m_samples)
    {
        file << "linear,"
            << static_cast<int>(sample.clientId) << ','
            << sample.sendServerMs << ','
            << sample.horizonMs << ','
            << sample.speed << ','
            << sample.yawRateDeg << ','
            << MOTION_NAMES[ClassifyMotion(sample.yawRateDeg)] << ','
            << sample.longitudinal << ','
            << sample.lateral << ','
            << sample.longitudinal / CAR_LENGTH << ','
            << sample.lateral / CAR_WIDTH << ','
            << sample.conditions.simulatedLatencyMs << ','
            << sample.conditions.simulatedDropRate << '\n';
    }
    return static_cast<bool>(file);
}

void PredictionErrorMeter::DrawDebugGUI()
{
    ImGui::Spacing();
    ImGui::SeparatorText("Prediction Error (Linear)");
    ImGui::TextDisabled("avg / max   Longitudinal: car lengths   Lateral: car widths");

    const char* AGE_LABELS[AGE_BUCKET_COUNT] = { "0-100ms", "100-200ms", "200-300ms", "300ms+" };

    constexpr ImGuiTableFlags TABLE_FLAGS =
        ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit;

    if (ImGui::BeginTable("PredictionErrorTable", 5, TABLE_FLAGS))
    {
        ImGui::TableSetupColumn("Age");
        ImGui::TableSetupColumn("Motion");
        ImGui::TableSetupColumn("Count");
        ImGui::TableSetupColumn("Longitudinal");
        ImGui::TableSetupColumn("Lateral");
        ImGui::TableHeadersRow();

        for (int age = 0; age < AGE_BUCKET_COUNT; ++age)
        {
            for (int motion = 0; motion < MOTION_KIND_COUNT; ++motion)
            {
                const Bucket& bucket = m_buckets[age][motion];

                ImGui::TableNextRow();
                ImGui::TableNextColumn(); ImGui::TextUnformatted(AGE_LABELS[age]);
                ImGui::TableNextColumn(); ImGui::TextUnformatted(MOTION_NAMES[motion]);
                ImGui::TableNextColumn(); ImGui::Text("%d", bucket.count);

                if (bucket.count == 0)
                {
                    ImGui::TableNextColumn(); ImGui::TextDisabled("-");
                    ImGui::TableNextColumn(); ImGui::TextDisabled("-");
                    continue;
                }

                const double avgLongitudinal = bucket.sumLongitudinal / bucket.count / CAR_LENGTH;
                const double avgLateral = bucket.sumLateral / bucket.count / CAR_WIDTH;
                ImGui::TableNextColumn(); ImGui::Text("%.2f / %.2f", avgLongitudinal, bucket.maxLongitudinal / CAR_LENGTH);
                ImGui::TableNextColumn(); ImGui::Text("%.2f / %.2f", avgLateral, bucket.maxLateral / CAR_WIDTH);
            }
        }
        ImGui::EndTable();
    }

    ImGui::PlotLines("##PredictionErrorPlot", m_plot.data(), PLOT_SIZE, m_plotOffset,
        "recent error (car lengths)", 0.0f, 2.0f, ImVec2(-1.0f, 50.0f));

    ImGui::Text("Recorded: %d / %d", static_cast<int>(m_samples.size()), static_cast<int>(MAX_SAMPLES));

    if (ImGui::Button("Reset##PredictionError"))
    {
        ResetStats();
    }
    ImGui::SameLine();
    if (ImGui::Button("Save CSV##PredictionError"))
    {
        std::error_code error;
        std::filesystem::create_directories("Log", error);

        const std::string path = "Log/prediction_error_" + MakeTimestamp() + ".csv";
        m_saveMessage = SaveCsv(path) ? ("Saved: " + path) : ("Failed to save: " + path);
    }
    if (!m_saveMessage.empty())
    {
        ImGui::TextWrapped("%s", m_saveMessage.c_str());
    }
}