#include "NetworkDiagnostics.h"
#include "NetworkPacket.h"
#include "NetworkClock.h"
#include "ClockSync.h"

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
    if (m_simulatedDropRate <= 0) return false;

    return m_dropDist(m_simRandomEngine) < m_simulatedDropRate;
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
    const char* DROP_RATE_LABEL = "パケットロス率 (%)";
    const char* LATENCY_LABEL = "人工遅延 (ms)";
    const char* JITTER_LABEL = "遅延の揺れ (±ms)";

    // スライダーの右に出る名前のぶんだけ幅を空ける（一番長い名前に合わせる）
    float labelWidth = 0.0f;
    for (const char* label : { DROP_RATE_LABEL, LATENCY_LABEL, JITTER_LABEL })
    {
        const float width = ImGui::CalcTextSize(label).x;
        if (width > labelWidth) labelWidth = width;
    }
    ImGui::PushItemWidth(-(labelWidth + ImGui::GetStyle().ItemInnerSpacing.x));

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
    ImGui::SliderInt(DROP_RATE_LABEL, &m_simulatedDropRate, 0, 100);
    ImGui::SliderInt(LATENCY_LABEL, &m_simulatedLatencyMs, 0, 500);
    ImGui::SliderInt(JITTER_LABEL, &m_simulatedJitterMs, 0, 200);

    // 遅延と揺れは他車の座標だけに掛ける（Ping に片側だけ掛けると、時計合わせが遅延の半分ずれるため）
    // 揺れを入れると順番の入れ替わりも起きるので、古いパケットを捨てる判定の確認もこれで行う
    if (m_simulatedJitterMs > 0)
    {
        ImGui::TextDisabled("後から送ったパケットが先に届くことがあります（古い方は捨てます）");
    }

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

    // 先頭の PushItemWidth と対にする（戻さないと、この後に描くUIの幅まで変わる）
    ImGui::PopItemWidth();
}