#include "NetworkDiagnostics.h"
#include "NetworkManager.h"

#include <imgui.h>

void NetworkDiagnostics::Init()
{
    m_lastPingTime = std::chrono::steady_clock::now();
}

void NetworkDiagnostics::UpdateBandwidth(float dt)
{
    m_bandwidthTimer += dt;
    if (m_bandwidthTimer < BANDWIDTH_SAMPLE_SEC) return;

    // 1秒間あたりのKBに変換する
    m_txKbps = (m_txBytesAcc / 1024.0f) / m_bandwidthTimer;
    m_rxKbps = (m_rxBytesAcc / 1024.0f) / m_bandwidthTimer;

    m_txHistory[m_bandwidthOffset] = m_txKbps;
    m_rxHistory[m_bandwidthOffset] = m_rxKbps;
    m_bandwidthOffset = (m_bandwidthOffset + 1) % HISTORY_SIZE;

    m_txBytesAcc = 0.0f;
    m_rxBytesAcc = 0.0f;
    m_bandwidthTimer = 0.0f;
}

bool NetworkDiagnostics::ShouldSendPing(float dt)
{
    m_pingTimer += dt;
    if (m_pingTimer < PING_INTERVAL_SEC) return false;

    m_pingTimer = 0.0f;

    // 応答が返ってきたときにRTTを計算できるよう、送信時刻をここで記録する
    // これを更新しないと「アプリ起動からの経過時間」を表示してしまう
    m_lastPingTime = std::chrono::steady_clock::now();
    return true;
}

void NetworkDiagnostics::OnPingReceived()
{
    const auto now = std::chrono::steady_clock::now();

    m_currentPing = std::chrono::duration<float, std::milli>(now - m_lastPingTime).count();
    m_pingHistory[m_pingHistoryOffset] = m_currentPing;
    m_pingHistoryOffset = (m_pingHistoryOffset + 1) % HISTORY_SIZE;
}

bool NetworkDiagnostics::ShouldDropPacket()
{
    if (m_simulatedDropRate <= 0) return false;

    return m_dropDist(m_simRandomEngine) < m_simulatedDropRate;
}

void NetworkDiagnostics::DrawDebugGUI(NetworkManager& udpManager)
{
    // 障害シミュレータ
    ImGui::SliderInt("Packet Drop Rate (%)", &m_simulatedDropRate, 0, 100);
    ImGui::SliderInt("Artificial Latency (ms)", &m_simulatedLatencyMs, 0, 500); // 最大500msの遅延
    ImGui::Checkbox("Simulate Disconnect", &m_simulateDisconnect);
    ImGui::Checkbox("Show Raw Server Ghost", &m_showGhost);

    // パケット順序逆転シミュレーター
    ImGui::Spacing();
    ImGui::SeparatorText("Sequence Validation Test");

    bool simOutOfOrder = udpManager.IsOutOfOrderSimulation();
    if (ImGui::Checkbox("Simulate Out-of-Order Packets", &simOutOfOrder))
    {
        udpManager.SetOutOfOrderSimulation(simOutOfOrder);
    }

    // シーケンスチェックで安全に破棄されたパケット数を表示（これがカウントされれば防御成功）
    ImGui::Text("Discarded Old Packets: %d", udpManager.GetDiscardedPacketCount());
    if (ImGui::Button("Reset Counter"))
    {
        udpManager.ResetDiscardedPacketCount();
    }

    // 帯域モニター
    ImGui::Spacing();
    ImGui::SeparatorText("Bandwidth Monitor");
    ImGui::Text("TX (Send): %.2f KB/s", m_txKbps);
    ImGui::Text("RX (Recv): %.2f KB/s", m_rxKbps);

    ImGui::PushItemWidth(-1);
    // 送信帯域グラフ
    ImGui::PushStyleColor(ImGuiCol_PlotLines, ImVec4(1.0f, 0.8f, 0.0f, 1.0f));
    ImGui::PlotLines("##TXGraph", m_txHistory, HISTORY_SIZE, m_bandwidthOffset, nullptr, 0.0f, 5.0f, ImVec2(0, 40));
    ImGui::PopStyleColor();

    // 受信帯域グラフ
    ImGui::PushStyleColor(ImGuiCol_PlotLines, ImVec4(0.0f, 0.8f, 1.0f, 1.0f));
    ImGui::PlotLines("##RXGraph", m_rxHistory, HISTORY_SIZE, m_bandwidthOffset, nullptr, 0.0f, 10.0f, ImVec2(0, 40));
    ImGui::PopStyleColor();
    ImGui::PopItemWidth();

    // ロスが有効な時は、目立つように警告色(赤)で文字を出す
    if (m_simulatedDropRate > 0)
    {
        ImGui::TextColored(ImVec4(1.0f, 0.2f, 0.2f, 1.0f), "WARNING: Packet Loss Active!");
    }
}