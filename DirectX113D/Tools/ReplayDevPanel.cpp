#include "Tools/ReplayDevPanel.h"
#include "Game/Replay/ReplayClock.h"
#include "Game/Replay/ReplayCarStreams.h"
#include "Game/Replay/InspectionCamera.h"
#include "Game/Replay/ReplayItemView.h"
#include "Game/Replay/ReplayGapMonitor.h"

#include <imgui.h>
#include <cstdio>
#include <vector>

namespace
{
    constexpr int32_t SEEK_STEP_MS = 5000; ///< ボタンで飛ぶ時間（← → キーと同じ）
}

void ReplayDevPanel::Draw()
{
    m_editorPanels.BeginInspector("リプレイ");

    // 再生の操作は、タブを切り替えても常に見えるように上に置く
    DrawPlaybackControls();
    ImGui::Separator();

    // 下にボタンの場所を空けて、残りをタブに使う（高さを負にすると「下から◯ピクセル空ける」意味）
    const float footerHeight = ImGui::GetFrameHeightWithSpacing() * 2.0f + 12.0f;
    ImGui::BeginChild("ReplayBody", ImVec2(0.0f, -footerHeight));

    // 折り返しはウィンドウごとの設定なので、子ウィンドウの中でももう一度決める
    ImGui::PushTextWrapPos(0.0f);
    if (ImGui::BeginTabBar("ReplayTabs"))
    {
        if (ImGui::BeginTabItem("カメラ###ReplayCamera"))
        {
            DrawCameraTab();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("予想###ReplayPrediction"))
        {
            if (m_targets.carStreams) m_targets.carStreams->DrawPredictionGUI();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("悪い回線###ReplayImpairment"))
        {
            if (m_targets.carStreams) m_targets.carStreams->DrawNetworkGUI();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("アイテム###ReplayItems"))
        {
            DrawItemTab();
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    ImGui::PopTextWrapPos();
    ImGui::EndChild();

    // ---- 下に固定 ----
    ImGui::Separator();
    ImGui::TextDisabled("Space/A 再生　←→ 5秒　↑↓ 速さ　Tab/X 見る車　C/Y カメラ　Enter/B 戻る");
    const bool isExitRequested = ImGui::Button("ロビーへ戻る", ImVec2(-1.0f, 26.0f));

    m_editorPanels.EndInspector();

    // パネルの幅が決まったので、ゲーム画面の下にずれのモニターを置く
    if (m_targets.gapMonitor && m_targets.measureGap)
    {
        m_editorPanels.DrawBottomPanel("ずれの確認", [this] { m_targets.gapMonitor->Draw(m_targets.measureGap()); });
    }

    // シーンの切り替えはパネルを閉じてから行う
    if (isExitRequested && m_targets.exitReplay)
    {
        m_targets.exitReplay();
    }
}

void ReplayDevPanel::DrawPlaybackControls()
{
    ReplayClock* clock = m_targets.clock;
    if (!clock || !m_targets.seekTo) return;

    const int32_t nowMs = clock->GetNowMs();
    const float nowSec = static_cast<float>(nowMs) / 1000.0f;
    const float startSec = static_cast<float>(clock->GetStartMs()) / 1000.0f;
    const float endSec = static_cast<float>(clock->GetEndMs()) / 1000.0f;
    ImGui::Text("%s　%.1f 秒 ／ %.1f 秒（GO から）", clock->IsPaused() ? "一時停止" : "再生中", nowSec, endSec);

    float seekSec = nowSec;
    ImGui::PushItemWidth(-1.0f);
    if (ImGui::SliderFloat("##Seek", &seekSec, startSec, endSec, "%.1f 秒"))
    {
        m_targets.seekTo(static_cast<int32_t>(seekSec * 1000.0f));
    }
    ImGui::PopItemWidth();

    if (ImGui::Button(clock->IsPaused() ? "再生" : "一時停止") && m_targets.togglePause)
    {
        m_targets.togglePause();
    }
    ImGui::SameLine();
    if (ImGui::Button("最初から"))
    {
        m_targets.seekTo(clock->GetStartMs());
    }
    ImGui::SameLine();
    if (ImGui::Button("-5秒")) m_targets.seekTo(clock->GetNowMs() - SEEK_STEP_MS);
    ImGui::SameLine();
    if (ImGui::Button("+5秒")) m_targets.seekTo(clock->GetNowMs() + SEEK_STEP_MS);

    ImGui::TextUnformatted("速さ");
    for (int i = 0; i < ReplayClock::SPEED_COUNT; ++i)
    {
        ImGui::SameLine();
        char label[16];
        snprintf(label, sizeof(label), "%.2gx##Speed", ReplayClock::SPEEDS[i]);
        if (ImGui::RadioButton(label, clock->GetSpeedIndex() == i)) clock->SetSpeedIndex(i);
    }

    if (m_targets.carStreams && m_targets.carStreams->IsCarParamsMismatch())
    {
        ImGui::TextColored(ImVec4(1.0f, 0.6f, 0.0f, 1.0f), "記録した時と車の性能が違います（物理の予想が記録した時と変わります）");
    }
}

void ReplayDevPanel::DrawCameraTab()
{
    // ---- 見る車 ----
    if (m_targets.cameraIndex && m_targets.carStreams)
    {
        int& cameraIndex = *m_targets.cameraIndex;
        ImGui::SeparatorText("見る車");
        if (ImGui::RadioButton("自車##Watch", cameraIndex == 0)) cameraIndex = 0;
        const std::vector<uint8_t>& remoteIds = m_targets.carStreams->GetCarIds();
        for (int i = 0; i < static_cast<int>(remoteIds.size()); ++i)
        {
            ImGui::SameLine();
            char label[32];
            snprintf(label, sizeof(label), "ID %d##Watch", static_cast<int>(remoteIds[i]));
            if (ImGui::RadioButton(label, cameraIndex == i + 1)) cameraIndex = i + 1;
        }
        if (remoteIds.empty())
        {
            ImGui::TextDisabled("この記録には他車がいません（ソロのレース）");
        }
        else
        {
            ImGui::TextDisabled("自車：本当の位置と、相手の画面に映っていた位置のずれ ／ 他車：届いた位置と、予想した位置のずれ");
        }
    }

    // ---- カメラの置き方 ----
    if (m_targets.inspectionCamera)
    {
        ImGui::SeparatorText("カメラの置き方");
        m_targets.inspectionCamera->DrawGUI();
    }

    // ---- 表示（どの車を描くかと、補間の余裕） ----
    if (m_targets.carStreams) m_targets.carStreams->DrawDisplayGUI();
}

void ReplayDevPanel::DrawItemTab()
{
    if (!m_targets.items || !m_targets.clock || !m_targets.seekTo) return;

    // 「見る」を押されたら、その場面の少し前から一番遅い速さで再生する
    if (const std::optional<int32_t> jumpMs = m_targets.items->DrawGUI(m_targets.clock->GetNowMs()))
    {
        m_targets.seekTo(*jumpMs);
        m_targets.clock->PlayAtSlowest();
    }
}
