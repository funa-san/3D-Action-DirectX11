#include "Network/Diagnostics/NetworkDiagnostics.h"
#include "NetworkPacket.h"
#include "Engine/Platform/NetworkClock.h"
#include "Network/Session/ClockSync.h"

#include <imgui.h>
#include <algorithm>

void NetworkDiagnostics::UpdateBandwidth(float dt)
{
    m_bandwidthTimer += dt;
    if (m_bandwidthTimer < BANDWIDTH_SAMPLE_SEC) return;

    m_txKbps = (m_txBytesAcc / 1024.0f) / m_bandwidthTimer;
    m_rxKbps = (m_rxBytesAcc / 1024.0f) / m_bandwidthTimer;

    m_txHistory[m_bandwidthOffset] = m_txKbps;
    m_rxHistory[m_bandwidthOffset] = m_rxKbps;
    m_bandwidthOffset = (m_bandwidthOffset + 1) % HISTORY_SIZE;

    m_txBytesAcc = 0.0f;
    m_rxBytesAcc = 0.0f;
    m_bandwidthTimer = 0.0f;
}

void NetworkDiagnostics::OnPingReceived(uint32_t sentTimeMs)
{
    // 送信時刻を往復させているので、応答が入れ違っても正しいRTTになる
    const uint32_t rttMs = NetworkClock::NowMs() - sentTimeMs;
    if (rttMs > MAX_VALID_RTT_MS) return;

    m_currentPing = static_cast<float>(rttMs);
    m_pingHistory[m_pingHistoryOffset] = m_currentPing;
    m_pingHistoryOffset = (m_pingHistoryOffset + 1) % HISTORY_SIZE;
}

bool NetworkDiagnostics::ShouldDropPacket()
{
    if (m_simulatedDropRate <= 0)
    {
        m_isInLossBurst = false;
        return false;
    }

    bool isDropped = false;
    if (m_simulatedDropRate >= 100)
    {
        isDropped = true;
    }
    else if (m_simulatedBurstLength <= 1)
    {
        // 1つずつ独立に落とす（前のパケットが落ちたかに関係なく、毎回同じ確率）
        m_isInLossBurst = false;
        isDropped = m_dropDist(m_simRandomEngine) < m_simulatedDropRate;
    }
    else
    {
        // Gilbert-Elliott モデル：届く状態と落ちる状態を行き来する
        // ・落ちる状態から抜ける確率を 1/L にすると、平均 L 個続けて落ちる
        // ・入る確率は、長い目で見た落ちる割合がロス率になるように決める（落ちる割合 = 入る ÷ (入る + 抜ける)）
        // ・ロス率が L/(L+1) を超えると入る確率が 1 を超えるので 1 で止める（その時は実際の割合が設定より下がる）
        const double lossRate = m_simulatedDropRate / 100.0;
        const double exitChance = 1.0 / m_simulatedBurstLength;
        const double enterChance = (std::min)(1.0, exitChance * lossRate / (1.0 - lossRate));

        const double switchChance = m_isInLossBurst ? exitChance : enterChance;
        if (m_chanceDist(m_simRandomEngine) < switchChance)
        {
            m_isInLossBurst = !m_isInLossBurst;
        }
        isDropped = m_isInLossBurst;
    }

    RecordLossResult(isDropped);
    return isDropped;
}

void NetworkDiagnostics::RecordLossResult(bool isDropped)
{
    ++m_lossJudged;
    if (!isDropped)
    {
        m_currentLossRun = 0;
        return;
    }

    ++m_lossDropped;
    if (m_currentLossRun == 0) ++m_lossRunCount; // 新しいかたまりの始まり
    ++m_currentLossRun;
    m_longestLossRun = (std::max)(m_longestLossRun, m_currentLossRun);
}

void NetworkDiagnostics::ResetLossStats()
{
    m_isInLossBurst = false;
    m_lossJudged = 0;
    m_lossDropped = 0;
    m_lossRunCount = 0;
    m_currentLossRun = 0;
    m_longestLossRun = 0;
}

NetworkDiagnostics::LossStats NetworkDiagnostics::GetLossStats() const
{
    LossStats stats;
    stats.judged = m_lossJudged;
    stats.dropped = m_lossDropped;
    stats.averageRun = (m_lossRunCount > 0)
        ? static_cast<float>(m_lossDropped) / static_cast<float>(m_lossRunCount) : 0.0f;
    stats.longestRun = m_longestLossRun;
    return stats;
}

std::chrono::milliseconds NetworkDiagnostics::NextPacketDelay()
{
    int delayMs = m_simulatedLatencyMs;

    // 揺れ幅の中で一様に散らす（遅延より揺れが大きいと負になるので、0 で止める）
    if (m_simulatedJitterMs > 0)
    {
        std::uniform_int_distribution<int> jitterDist(-m_simulatedJitterMs, m_simulatedJitterMs);
        delayMs += jitterDist(m_simRandomEngine);
    }
    return std::chrono::milliseconds((std::max)(delayMs, 0));
}

void NetworkDiagnostics::DrawDebugGUI(int malformedPacketCount, const ClockSync& clockSync)
{
    // ---- 時計合わせ ----
    ImGui::Spacing();
    ImGui::SeparatorText("時計合わせ");
    if (clockSync.IsSynced())
    {
        ImGui::Text("サーバーとの時差: %d ms", clockSync.GetOffsetMs());

        // 最小RTTのサンプルが入れ替わると、求めた時差が飛ぶ。使う時差は少しずつ寄せる
        const int32_t remainingMs = clockSync.GetTargetOffsetMs() - clockSync.GetOffsetMs();
        if (remainingMs != 0)
        {
            ImGui::SameLine();
            ImGui::TextDisabled("（あと %+d ms 寄せる）", remainingMs);
        }
        ImGui::Text("最小 RTT: %u ms（%d 回分から）", clockSync.GetBestRttMs(), clockSync.GetSampleCount());
        ImGui::Text("求めた時差が一度に飛んだ量: 最大 %d ms", clockSync.GetMaxTargetJumpMs());
        ImGui::TextDisabled("そのまま使うと、この分だけ他車の先読みの時間が一気に変わり、車が跳ねます");
    }
    else
    {
        ImGui::TextColored(ImVec4(1.0f, 0.6f, 0.0f, 1.0f), "まだ合っていません");
    }

    // ---- 障害シミュレータ ----
    ImGui::Spacing();
    ImGui::SeparatorText("悪い回線の再現");
    DrawImpairmentGUI();

    if (ImGui::Checkbox("切断テスト", &m_simulateDisconnect) && m_simulateDisconnect)
    {
        m_disconnectStartMs = NetworkClock::NowMs();
    }

    // 送受信を止めているので、続けるとサーバーのタイムアウトで切断される
    if (m_simulateDisconnect)
    {
        const float elapsedSec = static_cast<float>(NetworkClock::NowMs() - m_disconnectStartMs) / 1000.0f;
        ImGui::TextColored(ImVec4(1.0f, 0.2f, 0.2f, 1.0f), "切断テスト中: %.1f 秒", elapsedSec);
        ImGui::TextDisabled("このまま続けると、サーバーから切断されます");
    }

    ImGui::Checkbox("届いたままの位置を表示（ゴースト）", &m_showGhost);

    // ---- 受信の検証 ----
    // 遅れて届いて捨てた古いパケットの数は、他車の表示の欄に出す（新旧の判定は反映する直前に1回だけ行う）
    ImGui::Spacing();
    ImGui::SeparatorText("受信の検証");
    ImGui::Text("壊れていたパケット: %d", malformedPacketCount);

    // ---- 帯域 ----
    ImGui::Spacing();
    ImGui::SeparatorText("通信量");
    ImGui::Text("送信: %.2f KB/s", m_txKbps);
    ImGui::Text("受信: %.2f KB/s", m_rxKbps);

    ImGui::PushItemWidth(-1);
    ImGui::PushStyleColor(ImGuiCol_PlotLines, ImVec4(1.0f, 0.8f, 0.0f, 1.0f));
    ImGui::PlotLines("##TXGraph", m_txHistory, HISTORY_SIZE, m_bandwidthOffset, nullptr, 0.0f, 5.0f, ImVec2(0, 40));
    ImGui::PopStyleColor();

    ImGui::PushStyleColor(ImGuiCol_PlotLines, ImVec4(0.0f, 0.8f, 1.0f, 1.0f));
    ImGui::PlotLines("##RXGraph", m_rxHistory, HISTORY_SIZE, m_bandwidthOffset, nullptr, 0.0f, 10.0f, ImVec2(0, 40));
    ImGui::PopStyleColor();
    ImGui::PopItemWidth();

    if (m_simulatedDropRate > 0)
    {
        ImGui::TextColored(ImVec4(1.0f, 0.2f, 0.2f, 1.0f), "警告: パケットロスを再現中");
    }
}

void NetworkDiagnostics::DrawImpairmentGUI()
{
    const char* DROP_RATE_LABEL = "パケットロス率 (%)";
    const char* BURST_LABEL = "続けて落とす数 (平均)";
    const char* LATENCY_LABEL = "人工遅延 (ms)";
    const char* JITTER_LABEL = "遅延の揺れ (±ms)";

    // スライダーの右に出る名前のぶんだけ幅を空ける（一番長い名前に合わせる）
    float labelWidth = 0.0f;
    for (const char* label : { DROP_RATE_LABEL, BURST_LABEL, LATENCY_LABEL, JITTER_LABEL })
    {
        const float width = ImGui::CalcTextSize(label).x;
        if (width > labelWidth) labelWidth = width;
    }
    ImGui::PushItemWidth(-(labelWidth + ImGui::GetStyle().ItemInnerSpacing.x));

    // ロスの設定を変えたら記録をやり直す（前の設定の数字が混ざらないように）
    bool isLossSettingChanged = ImGui::SliderInt(DROP_RATE_LABEL, &m_simulatedDropRate, 0, 100);
    isLossSettingChanged |= ImGui::SliderInt(BURST_LABEL, &m_simulatedBurstLength, 1, MAX_BURST_LENGTH);
    if (isLossSettingChanged) ResetLossStats();

    // 設定どおりに落ちているかを、実際に落とした数で見せる
    const LossStats loss = GetLossStats();
    if (m_simulatedDropRate > 0 && loss.judged > 0)
    {
        const float actualRate = 100.0f * static_cast<float>(loss.dropped) / static_cast<float>(loss.judged);
        ImGui::Text("実際に落とした割合: %.1f %%（%d 個中 %d 個）", actualRate, loss.judged, loss.dropped);
        ImGui::Text("続けて落とした数: 平均 %.1f 個、最大 %d 個", loss.averageRun, loss.longestRun);
    }
    if (m_simulatedDropRate > 0 && m_simulatedBurstLength > 1)
    {
        // 受け取る側の回線が詰まった時の再現なので、どの車のパケットも同じ流れで落とす
        ImGui::TextDisabled("まとめて落とします（受け取る側の回線が詰まった時の再現）");
    }

    ImGui::SliderInt(LATENCY_LABEL, &m_simulatedLatencyMs, 0, 500);
    ImGui::SliderInt(JITTER_LABEL, &m_simulatedJitterMs, 0, 200);

    // 遅延と揺れは他車の座標だけに掛ける（Ping に片側だけ掛けると、時計合わせが遅延の半分ずれるため）
    // 揺れを入れると順番の入れ替わりも起きるので、古いパケットを捨てる判定の確認もこれで行う
    if (m_simulatedJitterMs > 0)
    {
        ImGui::TextDisabled("後から送ったパケットが先に届くことがあります（古い方は捨てます）");
    }

    // 先頭の PushItemWidth と対にする（戻さないと、この後に描くUIの幅まで変わる）
    ImGui::PopItemWidth();
}