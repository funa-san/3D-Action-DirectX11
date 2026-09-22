#include "NetworkDiagnostics.h"
#include "NetworkManager.h"
#include "NetworkClock.h"
#include "ClockSync.h"

#include <imgui.h>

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

void NetworkDiagnostics::DrawDebugGUI(NetworkManager& udpManager, float& sendRateHz, const ClockSync& clockSync)
{
    const float labelWidth = ImGui::CalcTextSize("Artificial Latency (ms)").x + ImGui::GetStyle().ItemInnerSpacing.x;
    ImGui::PushItemWidth(-labelWidth);

    // ---- 送信レート ----
    ImGui::SeparatorText("Send Rate");
    ImGui::SliderFloat("Position Send Rate", &sendRateHz, MIN_SEND_RATE_HZ, MAX_SEND_RATE_HZ, "%.0f Hz");

    const float theoreticalKbps = (sendRateHz * static_cast<float>(sizeof(PacketCarUpdate))) / 1024.0f;
    ImGui::Text("Theoretical: %.2f KB/s (%d bytes x %.0f Hz)",
        theoreticalKbps, static_cast<int>(sizeof(PacketCarUpdate)), sendRateHz);

    if (ImGui::SmallButton("60Hz")) sendRateHz = 60.0f;
    ImGui::SameLine();
    if (ImGui::SmallButton("30Hz")) sendRateHz = 30.0f;
    ImGui::SameLine();
    if (ImGui::SmallButton("20Hz")) sendRateHz = 20.0f;
    ImGui::SameLine();
    if (ImGui::SmallButton("10Hz")) sendRateHz = 10.0f;
    ImGui::SameLine();
    if (ImGui::SmallButton("5Hz"))  sendRateHz = 5.0f;

    // ---- 時計合わせ ----
    ImGui::Spacing();
    ImGui::SeparatorText("Clock Sync");
    if (clockSync.IsSynced())
    {
        ImGui::Text("Offset: %d ms", clockSync.GetOffsetMs());
        ImGui::Text("Best RTT: %u ms (%d samples)", clockSync.GetBestRttMs(), clockSync.GetSampleCount());
    }
    else
    {
        ImGui::TextColored(ImVec4(1.0f, 0.6f, 0.0f, 1.0f), "Not synced");
    }

    // ---- 障害シミュレータ ----
    ImGui::Spacing();
    ImGui::SeparatorText("Network Simulator");
    ImGui::SliderInt("Packet Drop Rate (%)", &m_simulatedDropRate, 0, 100);
    ImGui::SliderInt("Artificial Latency (ms)", &m_simulatedLatencyMs, 0, 500);

    if (ImGui::Checkbox("Simulate Disconnect", &m_simulateDisconnect) && m_simulateDisconnect)
    {
        m_disconnectStartMs = NetworkClock::NowMs();
    }

    // 送受信を止めているので、続けるとサーバーのタイムアウトで切断される
    if (m_simulateDisconnect)
    {
        const float elapsedSec = static_cast<float>(NetworkClock::NowMs() - m_disconnectStartMs) / 1000.0f;
        ImGui::TextColored(ImVec4(1.0f, 0.2f, 0.2f, 1.0f), "Disconnect test running: %.1f s", elapsedSec);
        ImGui::TextDisabled("Keep it on and the server will drop you.");
    }

    ImGui::Checkbox("Show Raw Server Ghost", &m_showGhost);

    // ---- 順序検証 ----
    ImGui::Spacing();
    ImGui::SeparatorText("Sequence Validation Test");

    bool simOutOfOrder = udpManager.IsOutOfOrderSimulation();
    if (ImGui::Checkbox("Simulate Out-of-Order Packets", &simOutOfOrder))
    {
        udpManager.SetOutOfOrderSimulation(simOutOfOrder);
    }

    ImGui::Text("Discarded Old Packets: %d", udpManager.GetDiscardedPacketCount());
    ImGui::Text("Malformed Packets: %d", udpManager.GetMalformedPacketCount());
    if (ImGui::Button("Reset Counter"))
    {
        udpManager.ResetDiscardedPacketCount();
    }

    // ---- 帯域 ----
    ImGui::Spacing();
    ImGui::SeparatorText("Bandwidth Monitor");
    ImGui::Text("TX (Send): %.2f KB/s", m_txKbps);
    ImGui::Text("RX (Recv): %.2f KB/s", m_rxKbps);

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
        ImGui::TextColored(ImVec4(1.0f, 0.2f, 0.2f, 1.0f), "WARNING: Packet Loss Active!");
    }

    // 先頭の PushItemWidth と対にする（戻さないと、この後に描くUIの幅まで変わる）
    ImGui::PopItemWidth();
}