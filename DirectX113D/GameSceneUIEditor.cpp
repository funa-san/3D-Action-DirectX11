#include "GameSceneUIEditor.h"
#include "GameSceneUI.h"
#include "GameSceneUILayout.h"

#include <imgui.h>
#include <string>

void GameSceneUIEditor::Draw(GameSceneUI& ui)
{
#ifdef _DEBUG
    ImGui::Begin("GameScene UI Setup");

    GameSceneUILayout& layout = ui.GetLayout();

    if (ImGui::CollapsingHeader("Lap Counter UI", ImGuiTreeNodeFlags_DefaultOpen))
    {
        ImGui::DragFloat2("Lap Base Pos", &layout.lapPos.x, 1.0f);
        ImGui::DragFloat("Lap Scale", &layout.lapScale, 0.01f);
        ImGui::DragFloat2("Lap Slash (/) Offset", &layout.lapSlashOffset.x, 1.0f);
        ImGui::DragFloat2("Lap Max (3) Offset", &layout.lapMaxOffset.x, 1.0f);
    }

    if (ImGui::CollapsingHeader("Speedometer UI", ImGuiTreeNodeFlags_DefaultOpen))
    {
        ImGui::DragFloat2("Speed Pos", &layout.speedPos.x, 1.0f);
        ImGui::DragFloat("Speed Scale", &layout.speedScale, 0.01f);
        ImGui::DragFloat("Speed Spacing", &layout.speedSpacing, 1.0f);
    }

    if (ImGui::CollapsingHeader("Ranking UI", ImGuiTreeNodeFlags_DefaultOpen))
    {
        ImGui::DragFloat2("Rank Pos", &layout.rankPos.x, 1.0f);
        ImGui::DragFloat("Rank Scale", &layout.rankScale, 0.01f);
    }

    if (ImGui::CollapsingHeader("Countdown UI", ImGuiTreeNodeFlags_DefaultOpen))
    {
        ImGui::DragFloat2("Countdown Pos", &layout.countdownPos.x, 1.0f);
        ImGui::DragFloat("Countdown Scale", &layout.countdownBaseScale, 0.01f);
        ImGui::DragFloat2("Go!! Offset (Center Fix)", &layout.goOffset.x, 1.0f);

        // ボタンを押すとUIのプレビュー再生が始まる
        if (ImGui::Button("Replay UI Animation", ImVec2(200, 30)))
        {
            ui.StartCountdownPreview();
        }
    }

    if (ImGui::CollapsingHeader("Goal UI", ImGuiTreeNodeFlags_DefaultOpen))
    {
        ImGui::DragFloat2("Goal Pos", &layout.goalPos.x, 1.0f);
        ImGui::DragFloat("Goal Scale", &layout.goalScale, 0.01f);
        ImGui::DragFloat2("Goal Offset (Center Fix)", &layout.goalOffset.x, 1.0f);

        if (ImGui::Button("Test Goal Animation", ImVec2(200, 30)))
        {
            ui.StartGoalPreview();
        }
    }

    if (ImGui::CollapsingHeader("Result Ranking UI", ImGuiTreeNodeFlags_DefaultOpen))
    {
        const bool isPreviewing = ui.IsRankingPreviewActive();
        if (ImGui::Button(isPreviewing ? "Stop Ranking Preview" : "Start Ranking Preview", ImVec2(200, 30)))
        {
            ui.ToggleRankingPreview();
        }
        ImGui::Spacing();

        ImGui::Text("1. Background Bar");
        ImGui::DragFloat2("1st Place Pos", &layout.resultRankPos[0].x, 1.0f);
        ImGui::DragFloat2("2nd Place Pos", &layout.resultRankPos[1].x, 1.0f);
        ImGui::DragFloat2("3rd Place Pos", &layout.resultRankPos[2].x, 1.0f);
        ImGui::DragFloat2("4th Place Pos", &layout.resultRankPos[3].x, 1.0f);
        ImGui::DragFloat("Bar Scale", &layout.resultBarScale, 0.01f);

        ImGui::Separator();
        for (int i = 0; i < 4; ++i)
        {
            const std::string label = "Rank " + std::to_string(i + 1) + " Settings";
            if (ImGui::TreeNode(label.c_str()))
            {
                ImGui::Text("Player Icon");
                ImGui::DragFloat2("Icon Offset", &layout.resultPlayerOffset[i].x, 1.0f);
                ImGui::DragFloat("Icon Scale", &layout.resultPlayerScale[i], 0.01f);

                ImGui::Text("Time Text");
                ImGui::DragFloat2("Time Offset", &layout.resultTimeOffset[i].x, 1.0f);
                ImGui::DragFloat("Time Scale", &layout.resultTimeScale[i], 0.01f);
                ImGui::DragFloat("Time Spacing", &layout.resultTimeSpacing[i], 0.5f);

                ImGui::TreePop();
            }
        }
    }

    if (ImGui::CollapsingHeader("Result Select UI", ImGuiTreeNodeFlags_DefaultOpen))
    {
        ImGui::DragFloat2("Base Pos", &layout.selectBasePos.x, 1.0f);
        ImGui::DragFloat("Spacing", &layout.selectSpacing, 1.0f);
        ImGui::DragFloat("Scale", &layout.selectScale, 0.01f);
    }

    ImGui::Separator();
    if (ImGui::Button("Save Config to JSON", ImVec2(200, 30)))
    {
        ui.SaveLayout();
    }

    ImGui::End();
#endif
}