#include "Validation/ClockRateMonitor.h"

void ClockRateMonitor::OnPing(uint8_t id, uint32_t clientTimeMs, uint64_t serverNowMs)
{
    ClientState& state = m_states[id];
    const Sample sample{ clientTimeMs, serverNowMs };

    // 最初の数件は、遅れが一番小さかったものを基準にする（たまたま遅れた1件を基準にしない）
    if (state.baseCount < BASE_SAMPLE_COUNT)
    {
        if (state.baseCount == 0 || HasLessDelay(sample, state.base)) state.base = sample;
        ++state.baseCount;
        return;
    }

    // それより後は直近の数件だけを覚えておき、速さを求める時に遅れが一番小さいものを使う
    state.recent[state.recentNext] = sample;
    state.recentNext = (state.recentNext + 1) % RECENT_SAMPLE_COUNT;
    if (state.recentCount < RECENT_SAMPLE_COUNT) ++state.recentCount;
}

std::optional<double> ClockRateMonitor::GetRateError(uint8_t id) const
{
    const ClientState& state = m_states[id];
    if (state.baseCount < BASE_SAMPLE_COUNT || state.recentCount == 0) return std::nullopt;

    const Sample* latest = &state.recent[0];
    for (int i = 1; i < state.recentCount; ++i)
    {
        if (HasLessDelay(state.recent[i], *latest)) latest = &state.recent[i];
    }

    const uint64_t serverElapsedMs = latest->serverMs - state.base.serverMs;
    if (serverElapsedMs < MIN_MEASURE_MS) return std::nullopt;

    // 同じ間に、クライアントの時計がサーバーの何倍進んだか（32bit の時刻は差で使えば一周しても正しい）
    const uint32_t clientElapsedMs = latest->clientMs - state.base.clientMs;
    return static_cast<double>(clientElapsedMs) / static_cast<double>(serverElapsedMs) - 1.0;
}

bool ClockRateMonitor::HasLessDelay(const Sample& a, const Sample& b)
{
    // 「a の受信 − a の送信 < b の受信 − b の送信」を、時計どうしの引き算をせずに比べる
    const int64_t serverDiffMs = static_cast<int64_t>(a.serverMs - b.serverMs);
    const int64_t clientDiffMs = static_cast<int32_t>(a.clientMs - b.clientMs);
    return serverDiffMs < clientDiffMs;
}