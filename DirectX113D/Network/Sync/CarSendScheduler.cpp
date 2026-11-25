#include "Network/Sync/CarSendScheduler.h"
#include "Engine/Core/FixedStepTimer.h"
#include "NetworkPacket.h"

#include <algorithm>
#include <cmath>
#include <imgui.h>

CarSendScheduler::Reason CarSendScheduler::Decide(uint32_t stateTimeMs, const CarInputState& input, float driftDistance, float nearestCarDistance)
{
    // 表示用に、受け手の画面での外れと、今の閾値を覚えておく
    m_lastDrift = driftDistance;
    m_lastDriftThreshold = GetDriftThreshold(nearestCarDistance);
    m_maxDrift = (std::max)(m_maxDrift, driftDistance);

    // グラフは物理のステップごとに1つ足す（外れは状態が進んだ時だけ変わる。FPS でグラフの長さが変わらない）
    if (stateTimeMs != m_lastHistoryStateMs)
    {
        m_lastHistoryStateMs = stateTimeMs;
        m_driftHistory[m_driftHistoryOffset] = driftDistance;
        m_driftHistoryOffset = (m_driftHistoryOffset + 1) % DRIFT_HISTORY_SIZE;
    }

    // 最初の状態は必ず送る（受け手が車を作れるように）
    if (!m_hasSent) return Reason::Interval;

    // 物理がまだ進んでいなければ、新しく伝えることがない（同じ状態を2回送らない）
    if (stateTimeMs == m_lastSentStateMs) return Reason::None;

    // 受け手の先読みが外れ始めるのは操作が変わった時なので、間隔を待たずに送る
    if (m_sendOnInputChange && IsInputChanged(input)) return Reason::InputChanged;

    // 操作が変わらなくても外れる（ぶつかって押された・ダートに入った）ので、外れそのものを見て送る
    if (m_sendOnDrift && driftDistance > m_lastDriftThreshold) return Reason::Drift;

    // 操作の変化を伝えたパケットが落ちても、1ステップ後のこれで届く（同じ操作を、次の状態と一緒にもう1回送る）
    if (m_hasPendingResend) return Reason::Redundant;

    // 決まった間隔が来たら送る（ステップの時刻で数えるので、FPS で間隔が変わらない）
    // 半ステップの余裕を見る（30Hz なら、16ms と 17ms が混ざっても2ステップごとに送れる）
    const uint32_t elapsedMs = stateTimeMs - m_lastSentStateMs;
    if (elapsedMs + FixedStepTimer::STEP_MS / 2 >= GetIntervalMs()) return Reason::Interval;

    return Reason::None;
}

void CarSendScheduler::OnSent(uint32_t stateTimeMs, const CarInputState& input, Reason reason, uint32_t nowMs)
{
    m_hasSent = true;
    m_lastSentStateMs = stateTimeMs;
    m_lastSentInput = input;

    // 操作の変化を送った直後だけ、次のステップでもう1回送る（もう1回送った後や、間隔で送った後は送らない）
    m_hasPendingResend = m_resendAfterInputChange && (reason == Reason::InputChanged);

    // ---- 計測 ----
    if (reason == Reason::InputChanged) ++m_inputSends;
    else if (reason == Reason::Drift) ++m_driftSends;
    else if (reason == Reason::Redundant) ++m_redundantSends;
    else ++m_intervalSends;

    // 物理が計算してから送るまでの時間（受け手はこの分も先読みすることになる）
    m_stalenessSumMs += nowMs - stateTimeMs;

    // 1秒ごとに表示用の値を確定する
    if (nowMs - m_windowStartMs >= STATS_WINDOW_MS)
    {
        const int sendCount = m_intervalSends + m_inputSends + m_driftSends + m_redundantSends;
        const float windowSec = static_cast<float>(nowMs - m_windowStartMs) / 1000.0f;

        m_intervalSendsPerSec = static_cast<int>(std::lround(m_intervalSends / windowSec));
        m_inputSendsPerSec = static_cast<int>(std::lround(m_inputSends / windowSec));
        m_driftSendsPerSec = static_cast<int>(std::lround(m_driftSends / windowSec));
        m_redundantSendsPerSec = static_cast<int>(std::lround(m_redundantSends / windowSec));
        m_averageStalenessMs = static_cast<float>(m_stalenessSumMs) / static_cast<float>(sendCount);
        m_maxDriftPerSec = m_maxDrift;

        m_windowStartMs = nowMs;
        m_intervalSends = 0;
        m_inputSends = 0;
        m_driftSends = 0;
        m_redundantSends = 0;
        m_stalenessSumMs = 0;
        m_maxDrift = 0.0f;
    }
}

void CarSendScheduler::Reset()
{
    m_hasSent = false;
    m_lastSentStateMs = 0;
    m_lastSentInput = CarInputState();
    m_hasPendingResend = false;
}

void CarSendScheduler::DrawDebugGUI()
{
    const char* RATE_LABEL = "決まった間隔";
    const char* NEAR_DRIFT_LABEL = "外れの閾値（近い時）";
    const char* FAR_DRIFT_LABEL = "外れの閾値（遠い時）";
    const char* NEAR_DISTANCE_LABEL = "近いとみなす距離";

    // スライダーの右に出る名前のぶんだけ幅を空ける（一番長い名前に合わせる。狭いパネルでも名前が切れない）
    float labelWidth = 0.0f;
    for (const char* label : { RATE_LABEL, NEAR_DRIFT_LABEL, FAR_DRIFT_LABEL, NEAR_DISTANCE_LABEL })
    {
        labelWidth = (std::max)(labelWidth, ImGui::CalcTextSize(label).x);
    }
    ImGui::PushItemWidth(-(labelWidth + ImGui::GetStyle().ItemInnerSpacing.x));

    ImGui::SeparatorText("座標の送信");

    ImGui::SliderFloat(RATE_LABEL, &m_sendRateHz, MIN_SEND_RATE_HZ, MAX_SEND_RATE_HZ, "%.0f Hz");
    if (ImGui::SmallButton("60Hz")) m_sendRateHz = 60.0f;
    ImGui::SameLine();
    if (ImGui::SmallButton("30Hz")) m_sendRateHz = 30.0f;
    ImGui::SameLine();
    if (ImGui::SmallButton("20Hz")) m_sendRateHz = 20.0f;
    ImGui::SameLine();
    if (ImGui::SmallButton("10Hz")) m_sendRateHz = 10.0f;
    ImGui::SameLine();
    if (ImGui::SmallButton("5Hz"))  m_sendRateHz = 5.0f;

    // 受け手は最後の操作が続くとみなして先読みするので、変わった瞬間に送るとずれが減る
    ImGui::Checkbox("操作が変わったらすぐ送る", &m_sendOnInputChange);
    ImGui::TextDisabled("切ると決まった間隔だけで送ります（先読みのずれの計測で比べる用）");

    // 操作の変化を伝えたパケットが落ちた時に、次の決まった間隔（30Hz なら最大33ms）まで待たずに済む
    ImGui::Checkbox("操作の変化は、次のステップでもう1回送る", &m_resendAfterInputChange);
    ImGui::TextDisabled("パケットロスの再現と一緒に使うと、切った時との違いが分かります");

    // 受け手と同じ外挿を送り手でも走らせ、外れが閾値を超えたら送る（DIS のデッドレコニングの閾値）
    ImGui::Checkbox("受け手の画面での外れが閾値を超えたら送る", &m_sendOnDrift);
    ImGui::TextDisabled("ぶつかった時・ダートに入った時など、操作が変わらなくても外れる時に効きます");
    ImGui::SliderFloat(NEAR_DRIFT_LABEL, &m_nearDrift, 5.0f, 200.0f, "%.0f");
    ImGui::SliderFloat(FAR_DRIFT_LABEL, &m_farDrift, 5.0f, 200.0f, "%.0f");
    ImGui::SliderFloat(NEAR_DISTANCE_LABEL, &m_nearDistance, 0.0f, 5000.0f, "%.0f");
    ImGui::Text("受け手の画面での外れ: 今 %.1f ／ 閾値 %.0f（直近1秒の最大 %.1f）", m_lastDrift, m_lastDriftThreshold, m_maxDriftPerSec);

    // 実際に送った回数（操作の変化と外れで送った分は、決まった間隔に上乗せされる。上限は物理と同じ60回）
    ImGui::Text("送った回数: 間隔 %d ＋ 操作の変化 %d ＋ 外れ %d ＋ もう1回 %d 回/秒",
        m_intervalSendsPerSec, m_inputSendsPerSec, m_driftSendsPerSec, m_redundantSendsPerSec);
    const int sendsPerSec = m_intervalSendsPerSec + m_inputSendsPerSec + m_driftSendsPerSec + m_redundantSendsPerSec;
    const float actualKbps = static_cast<float>(sendsPerSec * sizeof(PacketCarUpdate)) / 1024.0f;
    ImGui::Text("座標の通信量: %.2f KB/s（%d バイト × 回数）", actualKbps, static_cast<int>(sizeof(PacketCarUpdate)));

    // 回線には、中身のほかに IPv4（20バイト）と UDP（8バイト）のヘッダーが毎回付く。
    // 量子化で中身を 55→37バイトにしても、回線の上では 83→65バイト（約2割減）。回数を減らす方が効くのはこのため
    constexpr int UDP_IP_HEADER_BYTES = 28;
    const int wireBytes = static_cast<int>(sizeof(PacketCarUpdate)) + UDP_IP_HEADER_BYTES;
    const float wireKbps = static_cast<float>(sendsPerSec * wireBytes) / 1024.0f;
    ImGui::Text("回線の上では: %.2f KB/s（ヘッダー込み %d バイト × 回数）", wireKbps, wireBytes);

    // 物理の直後に送っているので、1フレームより短くなる（物理の前に送ると1フレーム分多くなる）
    ImGui::Text("送った状態の古さ: 平均 %.1f ms（物理が計算してから送るまで）", m_averageStalenessMs);

    // 先頭の PushItemWidth と対にする（戻さないと、この後に描くUIの幅まで変わる）
    ImGui::PopItemWidth();
}

CarSendScheduler::DisplayStats CarSendScheduler::GetDisplayStats() const
{
    DisplayStats stats;
    stats.intervalPerSec = m_intervalSendsPerSec;
    stats.inputPerSec = m_inputSendsPerSec;
    stats.driftPerSec = m_driftSendsPerSec;
    stats.redundantPerSec = m_redundantSendsPerSec;
    stats.stalenessMs = m_averageStalenessMs;
    stats.drift = m_lastDrift;
    stats.driftThreshold = m_lastDriftThreshold;
    stats.maxDrift = m_maxDriftPerSec;
    return stats;
}

bool CarSendScheduler::IsInputChanged(const CarInputState& input) const
{
    // ダッシュとスピンの始まりと終わりも、動きが大きく変わるのですぐ送る
    return input.handbrake != m_lastSentInput.handbrake
        || input.boost != m_lastSentInput.boost
        || input.spin != m_lastSentInput.spin
        || std::abs(input.accel - m_lastSentInput.accel) >= INPUT_CHANGE_THRESHOLD
        || std::abs(input.turn - m_lastSentInput.turn) >= INPUT_CHANGE_THRESHOLD;
}

uint32_t CarSendScheduler::GetIntervalMs() const
{
    const float rateHz = std::clamp(m_sendRateHz, MIN_SEND_RATE_HZ, MAX_SEND_RATE_HZ);
    return static_cast<uint32_t>(1000.0f / rateHz);
}

float CarSendScheduler::GetDriftThreshold(float nearestCarDistance) const
{
    return (nearestCarDistance < m_nearDistance) ? m_nearDrift : m_farDrift;
}