#include "Game/RemoteCar/PredictionErrorMeter.h"
#include "Game/Car/CarController.h"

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

    // 向きが変わる速さは、直前に届いたものとの差から求める
    Entry current;
    current.motion = actual;
    current.sendServerMs = sendServerMs;
    current.receivedServerMs = receivedServerMs;
    if (const Entry* previous = history.Newest())
    {
        const uint32_t intervalMs = sendServerMs - previous->sendServerMs;
        current.motion.yawRateDeg = RemotePrediction::EstimateYawRateDeg(previous->motion.yawDeg, actual.yawDeg, intervalMs);
        current.motion.courseRateDeg = RemotePrediction::EstimateCourseRateDeg(previous->motion, actual, intervalMs);
    }

    // 本当にこの状態だった瞬間（送信時刻）に、画面の先読みの元になっていた状態を探す
    const Entry* basis = history.FindLatestReceivedBy(sendServerMs);
    if (basis != nullptr)
    {
        const uint32_t horizonMs = sendServerMs - basis->sendServerMs;
        const float speed = std::hypot(actual.velX, actual.velZ);

        if (horizonMs <= MAX_HORIZON_MS && speed >= MIN_SPEED)
        {
            const float ageSec = static_cast<float>(horizonMs) / 1000.0f;

            // ずれを前後と横に分けるための、本当の車の向き
            const float yawRad = DirectX::XMConvertToRadians(actual.yawDeg);
            const float forwardX = std::sin(yawRad);
            const float forwardZ = std::cos(yawRad);

            Sample sample;
            sample.clientId = clientId;
            sample.sendServerMs = sendServerMs;
            sample.horizonMs = horizonMs;
            sample.speed = speed;
            sample.yawRateDeg = current.motion.yawRateDeg;
            sample.courseRateDeg = current.motion.courseRateDeg;
            sample.conditions = conditions;

            // 物理の先読みは「元の操作が続く」とみなすので、その前提が崩れたかを残しておく
            const CarInputState& heldInput = basis->motion.input;
            sample.inputChanged = heldInput.accel != actual.input.accel
                || heldInput.turn != actual.input.turn
                || heldInput.handbrake != actual.input.handbrake;

            // 同じ元の状態から、方式ごとにその瞬間の位置を先読みして比べる
            for (int predictor = 0; predictor < PREDICTOR_COUNT; ++predictor)
            {
                const RemoteMotion predicted = Predict(predictor, basis->motion, ageSec);
                const float dx = predicted.posX - actual.posX;
                const float dz = predicted.posZ - actual.posZ;
                sample.longitudinal[predictor] = std::abs(dx * forwardX + dz * forwardZ);
                sample.lateral[predictor] = std::abs(dx * forwardZ - dz * forwardX);
            }
            AddSample(sample);
        }
    }

    history.Push(current);
}

RemoteMotion PredictionErrorMeter::Predict(int predictor, const RemoteMotion& basis, float ageSec) const
{
    switch (predictor)
    {
    case PREDICTOR_ARC_YAW:    return RemotePrediction::PredictArc(basis, ageSec, basis.yawRateDeg);
    case PREDICTOR_ARC_COURSE: return RemotePrediction::PredictArc(basis, ageSec, basis.courseRateDeg);
    case PREDICTOR_PHYSICS:    return RemotePrediction::PredictPhysics(basis, ageSec, m_carParams);
    default:                   return RemotePrediction::PredictLinear(basis, ageSec);
    }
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

    for (int predictor = 0; predictor < PREDICTOR_COUNT; ++predictor)
    {
        bucket.sumLongitudinal[predictor] += sample.longitudinal[predictor];
        bucket.sumLateral[predictor] += sample.lateral[predictor];
        bucket.maxLongitudinal[predictor] = (std::max)(bucket.maxLongitudinal[predictor], sample.longitudinal[predictor]);
        bucket.maxLateral[predictor] = (std::max)(bucket.maxLateral[predictor], sample.lateral[predictor]);

        // グラフには前後と横をまとめた距離を、車長で何台分かにして出す
        m_plots[predictor][m_plotOffset] = std::hypot(sample.longitudinal[predictor], sample.lateral[predictor]) / CAR_LENGTH;
    }
    m_plotOffset = (m_plotOffset + 1) % PLOT_SIZE;

    if (m_samples.size() < MAX_SAMPLES) m_samples.push_back(sample);
}

void PredictionErrorMeter::ResetStats()
{
    m_buckets = {};
    m_samples.clear();
    m_plots = {};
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
    // 先頭にBOM（UTF-8の目印）を付けて、Excelで開いても日本語が文字化けしないようにする
    file.write("\xEF\xBB\xBF", 3);

    // 指数表記（1.01e-09 など）だと読みにくいので、小数は固定の桁で出す
    file << std::fixed << std::setprecision(4);

    // 1行に全方式のずれを並べて、同じ瞬間どうしで比べられるようにする
    file << "送り主ID,送信時刻(ms),先読みした時間(ms),速さ(1秒あたり),車の向きが変わる速さ(度/秒),進む向きが変わる速さ(度/秒),"
        "走り方,操作が変わった(1=はい),再現した遅延(ms),再現したロス(%),再現した揺れ(ms)";
    for (int predictor = 0; predictor < PREDICTOR_COUNT; ++predictor)
    {
        file << ",前後のずれ_" << PREDICTOR_LABELS[predictor] << "(車の長さ)"
            << ",横のずれ_" << PREDICTOR_LABELS[predictor] << "(車の幅)";
    }
    file << '\n';

    for (const Sample& sample : m_samples)
    {
        file << static_cast<int>(sample.clientId) << ','
            << sample.sendServerMs << ','
            << sample.horizonMs << ','
            << sample.speed << ','
            << sample.yawRateDeg << ','
            << sample.courseRateDeg << ','
            << MOTION_LABELS[ClassifyMotion(sample.yawRateDeg)] << ','
            << (sample.inputChanged ? 1 : 0) << ','
            << sample.conditions.simulatedLatencyMs << ','
            << sample.conditions.simulatedDropRate << ','
            << sample.conditions.simulatedJitterMs;

        for (int predictor = 0; predictor < PREDICTOR_COUNT; ++predictor)
        {
            file << ',' << sample.longitudinal[predictor] / CAR_LENGTH
                << ',' << sample.lateral[predictor] / CAR_WIDTH;
        }
        file << '\n';
    }
    return static_cast<bool>(file);
}

bool PredictionErrorMeter::SaveSummaryCsv(const std::string& path) const
{
    std::ofstream file(path);
    if (!file.is_open()) return false;
    // 先頭にBOM（UTF-8の目印）を付けて、Excelで開いても日本語が文字化けしないようにする
    file.write("\xEF\xBB\xBF", 3);

    // 走り方ごとに、ずれ（前後と横をまとめた距離。ゲーム内の距離）の平均と最大を出す
    // 1行1サンプルのCSVを集計した表で、そのままスライドや表計算に貼れる形にする
    constexpr int ALL_MOTION = MOTION_KIND_COUNT;

    struct Total
    {
        int count = 0;
        double sum = 0.0;
        float max = 0.0f;
    };
    std::array<std::array<Total, PREDICTOR_COUNT>, MOTION_KIND_COUNT + 1> totals = {};

    for (const Sample& sample : m_samples)
    {
        const int motion = ClassifyMotion(sample.yawRateDeg);
        for (int predictor = 0; predictor < PREDICTOR_COUNT; ++predictor)
        {
            const float distance = std::hypot(sample.longitudinal[predictor], sample.lateral[predictor]);
            for (const int row : { motion, ALL_MOTION })
            {
                Total& total = totals[row][predictor];
                total.count++;
                total.sum += distance;
                total.max = (std::max)(total.max, distance);
            }
        }
    }

    file << "走り方,件数";
    for (int predictor = 0; predictor < PREDICTOR_COUNT; ++predictor) file << ',' << PREDICTOR_LABELS[predictor];
    for (int predictor = 0; predictor < PREDICTOR_COUNT; ++predictor) file << ",最大_" << PREDICTOR_LABELS[predictor];
    file << '\n';

    file << std::fixed << std::setprecision(1);
    for (int row = 0; row <= ALL_MOTION; ++row)
    {
        const int count = totals[row][0].count;
        file << (row == ALL_MOTION ? "全体" : MOTION_LABELS[row]) << ',' << count;
        for (int predictor = 0; predictor < PREDICTOR_COUNT; ++predictor)
        {
            file << ',';
            if (count > 0) file << totals[row][predictor].sum / count;
        }
        for (int predictor = 0; predictor < PREDICTOR_COUNT; ++predictor)
        {
            file << ',';
            if (count > 0) file << totals[row][predictor].max;
        }
        file << '\n';
    }
    return static_cast<bool>(file);
}

void PredictionErrorMeter::DrawDebugGUI()
{
    ImGui::Spacing();
    ImGui::SeparatorText("先読みのずれ（計測）");

    // 表に出すずれの種類を切り替える
    if (ImGui::RadioButton("横（車幅で何台分）", m_showLateral)) m_showLateral = true;
    ImGui::SameLine();
    if (ImGui::RadioButton("前後（車長で何台分）", !m_showLateral)) m_showLateral = false;
    ImGui::TextDisabled("表の値: 平均（最大）");

    const char* AGE_LABELS[AGE_BUCKET_COUNT] = { "0〜100ms", "100〜200ms", "200〜300ms", "300ms以上" };

    // 方式が増えて横に収まらないときは横スクロールにする
    constexpr ImGuiTableFlags TABLE_FLAGS =
        ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_ScrollX;

    // 横スクロールの表は高さを決める必要があるので、行の数（見出しと余白を含む）とスクロールバーの分にする
    constexpr int TABLE_LINE_COUNT = AGE_BUCKET_COUNT * MOTION_KIND_COUNT + 2;
    const float tableHeight = ImGui::GetTextLineHeightWithSpacing() * TABLE_LINE_COUNT + ImGui::GetStyle().ScrollbarSize;

    if (ImGui::BeginTable("PredictionErrorTable", 3 + PREDICTOR_COUNT, TABLE_FLAGS, ImVec2(0.0f, tableHeight)))
    {
        // 横にスクロールしても、情報の古さと走り方は見えたままにする
        ImGui::TableSetupScrollFreeze(2, 1);

        ImGui::TableSetupColumn("情報の古さ");
        ImGui::TableSetupColumn("走り方");
        ImGui::TableSetupColumn("件数");
        for (int predictor = 0; predictor < PREDICTOR_COUNT; ++predictor)
        {
            ImGui::TableSetupColumn(PREDICTOR_LABELS[predictor]);
        }
        ImGui::TableHeadersRow();

        const float unit = m_showLateral ? CAR_WIDTH : CAR_LENGTH;

        for (int age = 0; age < AGE_BUCKET_COUNT; ++age)
        {
            for (int motion = 0; motion < MOTION_KIND_COUNT; ++motion)
            {
                const Bucket& bucket = m_buckets[age][motion];

                ImGui::TableNextRow();
                ImGui::TableNextColumn(); ImGui::TextUnformatted(AGE_LABELS[age]);
                ImGui::TableNextColumn(); ImGui::TextUnformatted(MOTION_LABELS[motion]);
                ImGui::TableNextColumn(); ImGui::Text("%d", bucket.count);

                for (int predictor = 0; predictor < PREDICTOR_COUNT; ++predictor)
                {
                    ImGui::TableNextColumn();
                    if (bucket.count == 0)
                    {
                        ImGui::TextDisabled("-");
                        continue;
                    }

                    const double sum = m_showLateral ? bucket.sumLateral[predictor] : bucket.sumLongitudinal[predictor];
                    const float maxValue = m_showLateral ? bucket.maxLateral[predictor] : bucket.maxLongitudinal[predictor];
                    ImGui::Text("%.2f (%.2f)", sum / bucket.count / unit, maxValue / unit);
                }
            }
        }
        ImGui::EndTable();
    }

    // 方式ごとの最近のずれ（前後と横をまとめた距離を、車長で何台分か）
    ImGui::TextDisabled("最近のずれ（前後と横をまとめた距離、車長で何台分）");
    for (int predictor = 0; predictor < PREDICTOR_COUNT; ++predictor)
    {
        ImGui::PushID(predictor);
        ImGui::PlotLines("##PredictionErrorPlot", m_plots[predictor].data(), PLOT_SIZE, m_plotOffset,
            PREDICTOR_LABELS[predictor], 0.0f, 2.0f, ImVec2(-1.0f, 35.0f));
        ImGui::PopID();
    }

    ImGui::Text("記録: %d / %d 件", static_cast<int>(m_samples.size()), static_cast<int>(MAX_SAMPLES));

    if (ImGui::Button("リセット##PredictionError"))
    {
        ResetStats();
    }
    ImGui::SameLine();
    if (ImGui::Button("CSVに保存##PredictionError"))
    {
        std::error_code error;
        std::filesystem::create_directories("Log", error);

        const std::string stamp = MakeTimestamp();
        const std::string path = "Log/prediction_error_" + stamp + ".csv";
        const std::string summaryPath = "Log/prediction_error_" + stamp + "_summary.csv";
        const bool saved = SaveCsv(path) && SaveSummaryCsv(summaryPath);
        m_saveMessage = saved ? ("保存しました: " + path + " と " + summaryPath) : ("保存できませんでした: " + path);
    }
    if (!m_saveMessage.empty())
    {
        ImGui::TextWrapped("%s", m_saveMessage.c_str());
    }
}