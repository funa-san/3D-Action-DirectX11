#include "Tools/NetworkMonitorPanel.h"
#include "Network/Session/MultiplayerManager.h"
#include "Game/RemoteCar/RemoteCarManager.h"
#include "Engine/Utility/TransformData.h"
#include "Game/Item/ItemSlot.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <vector>
#include <imgui.h>

namespace
{
    const ImVec4 GOOD_COLOR(0.45f, 0.9f, 0.45f, 1.0f);   ///< 良い
    const ImVec4 WARN_COLOR(1.0f, 0.8f, 0.25f, 1.0f);    ///< 注意
    const ImVec4 BAD_COLOR(1.0f, 0.4f, 0.4f, 1.0f);      ///< 悪い
    const ImVec4 HEADER_COLOR(0.2f, 0.8f, 1.0f, 1.0f);   ///< 列の見出し

    constexpr float GOOD_RTT_MS = 80.0f;   ///< RTT がこれ以下なら良い
    constexpr float WARN_RTT_MS = 150.0f;  ///< RTT がこれ以下なら注意（超えたら悪い）
    constexpr float GOOD_AGE_MS = 100.0f;  ///< 他車のパケットが届いた時の遅れが、これ以下なら良い
    constexpr float WARN_AGE_MS = 200.0f;  ///< これ以下なら注意（超えたら悪い）
    constexpr float GRAPH_HEIGHT = 32.0f;  ///< 小さいグラフの高さ

    /// @brief 小さいほど良い値の色（good 以下は緑、warn 以下は黄、それより大きいと赤）
    ImVec4 ColorFor(float value, float good, float warn)
    {
        if (value <= good) return GOOD_COLOR;
        if (value <= warn) return WARN_COLOR;
        return BAD_COLOR;
    }

    /// @brief 列の見出し
    void Header(const char* text)
    {
        ImGui::TextColored(HEADER_COLOR, "%s", text);
        ImGui::Separator();
    }
}

void NetworkMonitorPanel::Draw(const MultiplayerManager& network, const RemoteCarManager* remoteCars, const TransformData* localTransform) const
{
    if (!network.IsOnlineMode())
    {
        ImGui::TextDisabled("オフライン（ソロ）です。オンラインで走ると、ここに通信の数字が出ます。");
        return;
    }

    // 文章は列の幅で折り返す（狭い画面でも切れない）
    ImGui::PushTextWrapPos(0.0f);

    constexpr ImGuiTableFlags TABLE_FLAGS = ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingStretchSame;
    if (ImGui::BeginTable("NetworkMonitor", 5, TABLE_FLAGS))
    {
        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0);
        DrawConnectionColumn(network);
        ImGui::TableSetColumnIndex(1);
        DrawSendColumn(network);
        ImGui::TableSetColumnIndex(2);
        DrawRemoteCarsColumn(network, remoteCars, localTransform);
        ImGui::TableSetColumnIndex(3);
        DrawItemColumn(network);
        ImGui::TableSetColumnIndex(4);
        DrawSimulationColumn(network);
        ImGui::EndTable();
    }

    ImGui::PopTextWrapPos();
}

void NetworkMonitorPanel::DrawConnectionColumn(const MultiplayerManager& network) const
{
    Header("回線");
    ImGui::Text("ID %d ／ 部屋 %d 人", static_cast<int>(network.GetMyClientId()), network.GetRoomMemberCount());

    const float rttMs = network.GetCurrentPing();
    ImGui::Text("RTT");
    ImGui::SameLine();
    ImGui::TextColored(ColorFor(rttMs, GOOD_RTT_MS, WARN_RTT_MS), "%.0f ms", rttMs);

    const ClockSync& clock = network.GetClock();
    if (clock.IsSynced())
    {
        ImGui::SameLine();
        ImGui::TextDisabled("（最小 %u）", clock.GetBestRttMs());

        // 求めた時差へ少しずつ寄せている間は、残りも出す（スルー）
        ImGui::Text("時計の時差 %+d ms", clock.GetOffsetMs());
        const int32_t remainingMs = clock.GetTargetOffsetMs() - clock.GetOffsetMs();
        if (remainingMs != 0)
        {
            ImGui::SameLine();
            ImGui::TextDisabled("（寄せ中 %+d）", remainingMs);
        }
    }
    else
    {
        ImGui::TextColored(WARN_COLOR, "時計はまだ合っていません");
    }

    const NetworkDiagnostics& diagnostics = network.GetDiagnostics();
    ImGui::Text("送信 %.1f ／ 受信 %.1f KB/s", diagnostics.GetTxKbps(), diagnostics.GetRxKbps());

    // RTT の推移（縦は自動で合わせる）
    ImGui::PushStyleColor(ImGuiCol_PlotLines, HEADER_COLOR);
    ImGui::PlotLines("##RttGraph", network.GetPingHistory(), NetworkDiagnostics::HISTORY_SIZE,
        network.GetPingHistoryOffset(), nullptr, 0.0f, FLT_MAX, ImVec2(-FLT_MIN, GRAPH_HEIGHT));
    ImGui::PopStyleColor();
}

void NetworkMonitorPanel::DrawSendColumn(const MultiplayerManager& network) const
{
    Header("自車の送信");

    const CarSendScheduler& scheduler = network.GetSendScheduler();
    const CarSendScheduler::DisplayStats stats = scheduler.GetDisplayStats();
    const int totalPerSec = stats.intervalPerSec + stats.inputPerSec + stats.driftPerSec + stats.redundantPerSec;
    ImGui::Text("%d 回/秒", totalPerSec);
    ImGui::SameLine();
    ImGui::TextDisabled("（間隔 %d・操作 %d・外れ %d・もう1回 %d）",
        stats.intervalPerSec, stats.inputPerSec, stats.driftPerSec, stats.redundantPerSec);

    // 相手の画面での自分の外れ（受け手と同じ外挿を、送り手でも走らせて測った値）
    // 閾値までは緑、その2倍までは黄、それより大きいと赤
    ImGui::Text("相手の画面での外れ");
    ImGui::TextColored(ColorFor(stats.drift, stats.driftThreshold, stats.driftThreshold * 2.0f), "今 %.1f", stats.drift);
    ImGui::SameLine();
    ImGui::TextDisabled("／ 閾値 %.0f ／ 1秒の最大 %.1f", stats.driftThreshold, stats.maxDrift);

    // 外れの推移（縦の真ん中が閾値）
    const float graphMax = (std::max)(stats.driftThreshold * 2.0f, 1.0f);
    ImGui::PushStyleColor(ImGuiCol_PlotLines, GOOD_COLOR);
    ImGui::PlotLines("##DriftGraph", scheduler.GetDriftHistory(), CarSendScheduler::DRIFT_HISTORY_SIZE,
        scheduler.GetDriftHistoryOffset(), nullptr, 0.0f, graphMax, ImVec2(-FLT_MIN, GRAPH_HEIGHT));
    ImGui::PopStyleColor();

    ImGui::Text("送った状態の古さ %.1f ms", stats.stalenessMs);
}

void NetworkMonitorPanel::DrawRemoteCarsColumn(const MultiplayerManager& network, const RemoteCarManager* remoteCars,
    const TransformData* localTransform) const
{
    Header("他車");

    if (remoteCars == nullptr || remoteCars->GetCars().empty())
    {
        ImGui::TextDisabled("他車はまだいません");
    }
    else
    {
        // ID の順に並べる（unordered_map の順番は、車が増えるたびに変わりうる）
        std::vector<const RemoteCarDrive*> drives;
        for (const auto& [id, car] : remoteCars->GetCars())
        {
            if (car.drive != nullptr) drives.push_back(car.drive);
        }
        std::sort(drives.begin(), drives.end(),
            [](const RemoteCarDrive* a, const RemoteCarDrive* b) { return a->GetId() < b->GetId(); });

        constexpr ImGuiTableFlags CAR_TABLE_FLAGS = ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_RowBg;
        if (ImGui::BeginTable("RemoteCars", 4, CAR_TABLE_FLAGS))
        {
            ImGui::TableSetupColumn("ID");
            ImGui::TableSetupColumn("遅れ");
            ImGui::TableSetupColumn("距離");
            ImGui::TableSetupColumn("状態");
            ImGui::TableHeadersRow();

            for (const RemoteCarDrive* drive : drives)
            {
                ImGui::TableNextRow();

                ImGui::TableSetColumnIndex(0);
                ImGui::Text("%d", static_cast<int>(drive->GetId()));

                // 最後のパケットが届いた時点で、送り手が計算してからどれだけ経っていたか
                ImGui::TableSetColumnIndex(1);
                const float ageMs = static_cast<float>(drive->GetLastPacketAgeMs());
                ImGui::TextColored(ColorFor(ageMs, GOOD_AGE_MS, WARN_AGE_MS), "%.0f ms", ageMs);

                ImGui::TableSetColumnIndex(2);
                if (localTransform != nullptr)
                {
                    const float distance = std::hypot(drive->GetPosX() - localTransform->posX, drive->GetPosZ() - localTransform->posZ);
                    ImGui::Text("%.0f", distance);
                }
                else
                {
                    ImGui::TextDisabled("-");
                }

                ImGui::TableSetColumnIndex(3);
                if (drive->IsTimeout())       ImGui::TextColored(BAD_COLOR, "途絶");
                else if (drive->IsFinished()) ImGui::TextDisabled("完走");
                else                          ImGui::TextColored(GOOD_COLOR, "走行中");
            }
            ImGui::EndTable();
        }
    }

    // 揺れで順番が入れ替わると増える（揺れが 0 で増えたら、本物の回線で入れ替わっている）
    ImGui::TextDisabled("捨てた古いパケット %d ／ 壊れたパケット %d",
        network.GetStalePacketCount(), network.GetMalformedPacketCount());
}

void NetworkMonitorPanel::DrawItemColumn(const MultiplayerManager& network) const
{
    Header("アイテム");

    const ItemSync::Stats& stats = network.GetItemSync().GetStats();
    if (stats.claimsSent == 0 && stats.decidedByTime == 0)
    {
        ImGui::TextDisabled("まだ箱に触れていません");
        return;
    }

    ImGui::Text("送った請求 %d", stats.claimsSent);
    ImGui::Text("取れた %d ／ 取られた %d ／ 受け付けられず %d", stats.won, stats.lost, stats.rejected);

    // 触れてから確定が届くまでの時間。取得中のゲージ（PICKUP_SHOW_MS）に収まっていれば、待ち時間は見えない
    // ゲージの 8 割までは緑、ゲージまでは黄、ゲージを超えたら赤（待たされているのが見える）
    if (stats.won > 0)
    {
        const float gaugeMs = static_cast<float>(ItemSlot::PICKUP_SHOW_MS);
        const uint32_t averageMs = static_cast<uint32_t>(stats.totalConfirmMs / static_cast<uint64_t>(stats.won));

        ImGui::Text("触れてから確定まで");
        ImGui::TextColored(ColorFor(static_cast<float>(stats.lastConfirmMs), gaugeMs * 0.8f, gaugeMs), "最後 %u ms", stats.lastConfirmMs);
        ImGui::SameLine();
        ImGui::TextDisabled("（平均 %u ／ 最大 %u ／ ゲージ %u）", averageMs, stats.maxConfirmMs, ItemSlot::PICKUP_SHOW_MS);
    }

    // 届いた順で決めていたら、取った人が違っていた回数（時刻で決めた効果が出た回数）
    ImGui::Text("届いた順と違う人が取った %d 回", stats.decidedByTime);

    // 請求と結果を何で送っているか（サーバーの起動引数で決まる）。RUDP なら、送り直しが起きた数も出す
    if (network.GetItemTransport() == ItemTransport::Tcp)
    {
        ImGui::TextDisabled("送り方 TCP（比べるための設定）");
        return;
    }

    const ReliableChannel& reliable = network.GetReliableChannel();
    const ReliableChannelStats& rudp = reliable.GetStats();
    ImGui::Text("送り方 RUDP");
    ImGui::TextDisabled("送り直し %llu ／ 重複 %llu ／ 往復 %.0f ms",
        static_cast<unsigned long long>(rudp.resends), static_cast<unsigned long long>(rudp.duplicates), reliable.GetRttMs());
}

void NetworkMonitorPanel::DrawSimulationColumn(const MultiplayerManager& network) const
{
    Header("再現中の悪い回線");

    const NetworkDiagnostics& diagnostics = network.GetDiagnostics();
    const int latencyMs = static_cast<int>(diagnostics.GetSimulatedLatency().count());
    const int jitterMs = diagnostics.GetSimulatedJitterMs();
    const int dropRate = diagnostics.GetSimulatedDropRate();
    const bool isDisconnecting = diagnostics.IsSimulatingDisconnect();

    if (isDisconnecting)
    {
        ImGui::TextColored(BAD_COLOR, "切断テスト中");
    }

    if (latencyMs == 0 && jitterMs == 0 && dropRate == 0 && !isDisconnecting)
    {
        ImGui::TextColored(GOOD_COLOR, "なし（本物の回線のまま）");
    }
    else
    {
        ImGui::Text("遅延 %d ms ± %d", latencyMs, jitterMs);
        ImGui::Text("ロス %d %%（続けて %d 個）", dropRate, diagnostics.GetSimulatedBurstLength());

        // 設定どおりに落ちているかを、実際に落とした数で見せる
        const NetworkDiagnostics::LossStats loss = diagnostics.GetLossStats();
        if (dropRate > 0 && loss.judged > 0)
        {
            const float actualRate = 100.0f * static_cast<float>(loss.dropped) / static_cast<float>(loss.judged);
            ImGui::Text("実際 %.1f %% ／ 最大 %d 個続けて", actualRate, loss.longestRun);
        }
    }

    // Ping に片側だけ掛けると時計合わせがずれるので、他車の座標と、アイテムの請求にだけ掛けている
    ImGui::TextDisabled("他車の座標（UDP）とアイテムの請求に掛けています（ロスは座標だけ）");
}