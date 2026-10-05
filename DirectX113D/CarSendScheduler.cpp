#include "CarSendScheduler.h"
#include "FixedStepTimer.h"
#include "NetworkPacket.h"

#include <algorithm>
#include <cmath>
#include <imgui.h>

CarSendScheduler::Reason CarSendScheduler::Decide(uint32_t stateTimeMs, const CarInputState& input) const
{
    // 最初の状態は必ず送る（受け手が車を作れるように）
    if (!m_hasSent) return Reason::Interval;

    // 物理がまだ進んでいなければ、新しく伝えることがない（同じ状態を2回送らない）
    if (stateTimeMs == m_lastSentStateMs) return Reason::None;

    // 受け手の先読みが外れ始めるのは操作が変わった時なので、間隔を待たずに送る
    if (m_sendOnInputChange && IsInputChanged(input)) return Reason::InputChanged;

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
    else if (reason == Reason::Redundant) ++m_redundantSends;
    else ++m_intervalSends;

    // 物理が計算してから送るまでの時間（受け手はこの分も先読みすることになる）
    m_stalenessSumMs += nowMs - stateTimeMs;

    // 1秒ごとに表示用の値を確定する
    if (nowMs - m_windowStartMs >= STATS_WINDOW_MS)
    {
        const int sendCount = m_intervalSends + m_inputSends + m_redundantSends;
        const float windowSec = static_cast<float>(nowMs - m_windowStartMs) / 1000.0f;

        m_intervalSendsPerSec = static_cast<int>(std::lround(m_intervalSends / windowSec));
        m_inputSendsPerSec = static_cast<int>(std::lround(m_inputSends / windowSec));
        m_redundantSendsPerSec = static_cast<int>(std::lround(m_redundantSends / windowSec));
        m_averageStalenessMs = static_cast<float>(m_stalenessSumMs) / static_cast<float>(sendCount);

        m_windowStartMs = nowMs;
        m_intervalSends = 0;
        m_inputSends = 0;
        m_redundantSends = 0;
        m_stalenessSumMs = 0;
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
    ImGui::SeparatorText("座標の送信");

    ImGui::SliderFloat("決まった間隔", &m_sendRateHz, MIN_SEND_RATE_HZ, MAX_SEND_RATE_HZ, "%.0f Hz");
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

    // 実際に送った回数（操作の変化で送った分は、決まった間隔に上乗せされる。上限は物理と同じ60回）
    ImGui::Text("送った回数: 間隔 %d ＋ 操作の変化 %d ＋ もう1回 %d 回/秒",
        m_intervalSendsPerSec, m_inputSendsPerSec, m_redundantSendsPerSec);
    const int sendsPerSec = m_intervalSendsPerSec + m_inputSendsPerSec + m_redundantSendsPerSec;
    const float actualKbps = static_cast<float>(sendsPerSec * sizeof(PacketCarUpdate)) / 1024.0f;
    ImGui::Text("座標の通信量: %.2f KB/s（%d バイト × 回数）", actualKbps, static_cast<int>(sizeof(PacketCarUpdate)));

    // 物理の直後に送っているので、1フレームより短くなる（物理の前に送ると1フレーム分多くなる）
    ImGui::Text("送った状態の古さ: 平均 %.1f ms（物理が計算してから送るまで）", m_averageStalenessMs);
}

bool CarSendScheduler::IsInputChanged(const CarInputState& input) const
{
    return input.handbrake != m_lastSentInput.handbrake
        || std::abs(input.accel - m_lastSentInput.accel) >= INPUT_CHANGE_THRESHOLD
        || std::abs(input.turn - m_lastSentInput.turn) >= INPUT_CHANGE_THRESHOLD;
}

uint32_t CarSendScheduler::GetIntervalMs() const
{
    const float rateHz = std::clamp(m_sendRateHz, MIN_SEND_RATE_HZ, MAX_SEND_RATE_HZ);
    return static_cast<uint32_t>(1000.0f / rateHz);
}