#include "GameSceneUIEditor.h"
#include "GameSceneUI.h"
#include "GameSceneUILayout.h"

#include <imgui.h>
#include <string>

void GameSceneUIEditor::Draw(GameSceneUI& ui)
{
#ifdef _DEBUG
    // ウィンドウの生成は呼び出し側が行う
    GameSceneUILayout& layout = ui.GetLayout();

    // 見出しが違っても同じウィンドウの中なので、同じ名前は ## の後ろで区別する
    // （画面には ## より前だけが出る。区別しないと別の項目なのに同じ部品として扱われる）
    ImGui::PushItemWidth(ImGui::GetContentRegionAvail().x * 0.55f);

    if (ImGui::CollapsingHeader("周回表示", ImGuiTreeNodeFlags_DefaultOpen))
    {
        ImGui::DragFloat2("位置##Lap", &layout.lapPos.x, 1.0f);
        ImGui::DragFloat("拡大率##Lap", &layout.lapScale, 0.01f);
        ImGui::DragFloat2("「/」の位置のずれ##Lap", &layout.lapSlashOffset.x, 1.0f);
        ImGui::DragFloat2("最大周回数の位置のずれ##Lap", &layout.lapMaxOffset.x, 1.0f);
    }

    if (ImGui::CollapsingHeader("スピードメーター", ImGuiTreeNodeFlags_DefaultOpen))
    {
        ImGui::DragFloat2("位置##Speed", &layout.speedPos.x, 1.0f);
        ImGui::DragFloat("拡大率##Speed", &layout.speedScale, 0.01f);
        ImGui::DragFloat("数字の間隔##Speed", &layout.speedSpacing, 1.0f);
    }

    if (ImGui::CollapsingHeader("順位表示", ImGuiTreeNodeFlags_DefaultOpen))
    {
        ImGui::DragFloat2("位置##Rank", &layout.rankPos.x, 1.0f);
        ImGui::DragFloat("拡大率##Rank", &layout.rankScale, 0.01f);
    }

    if (ImGui::CollapsingHeader("カウントダウン", ImGuiTreeNodeFlags_DefaultOpen))
    {
        ImGui::DragFloat2("位置##Countdown", &layout.countdownPos.x, 1.0f);
        ImGui::DragFloat("拡大率##Countdown", &layout.countdownBaseScale, 0.01f);
        ImGui::DragFloat2("「GO!!」の位置のずれ##Countdown", &layout.goOffset.x, 1.0f);

        // ボタンを押すとUIのプレビュー再生が始まる
        if (ImGui::Button("カウントダウンを再生", ImVec2(-1, 30)))
        {
            ui.StartCountdownPreview();
        }
    }

    if (ImGui::CollapsingHeader("ゴール演出", ImGuiTreeNodeFlags_DefaultOpen))
    {
        ImGui::DragFloat2("位置##Goal", &layout.goalPos.x, 1.0f);
        ImGui::DragFloat("拡大率##Goal", &layout.goalScale, 0.01f);
        ImGui::DragFloat2("位置のずれ（中央合わせ）##Goal", &layout.goalOffset.x, 1.0f);

        if (ImGui::Button("ゴール演出を再生", ImVec2(-1, 30)))
        {
            ui.StartGoalPreview();
        }
    }

    if (ImGui::CollapsingHeader("リザルトの順位表", ImGuiTreeNodeFlags_DefaultOpen))
    {
        const bool isPreviewing = ui.IsRankingPreviewActive();
        if (ImGui::Button(isPreviewing ? "プレビューを止める" : "プレビューを始める", ImVec2(-1, 30)))
        {
            ui.ToggleRankingPreview();
        }
        ImGui::Spacing();

        ImGui::TextUnformatted("1. 背景の帯");
        ImGui::DragFloat2("1位の位置", &layout.resultRankPos[0].x, 1.0f);
        ImGui::DragFloat2("2位の位置", &layout.resultRankPos[1].x, 1.0f);
        ImGui::DragFloat2("3位の位置", &layout.resultRankPos[2].x, 1.0f);
        ImGui::DragFloat2("4位の位置", &layout.resultRankPos[3].x, 1.0f);
        ImGui::DragFloat("帯の拡大率", &layout.resultBarScale, 0.01f);

        ImGui::Separator();
        for (int i = 0; i < 4; ++i)
        {
            // TreeNode の中は順位ごとに区別されるので、同じ名前を使ってよい
            const std::string label = std::to_string(i + 1) + "位の設定";
            if (ImGui::TreeNode(label.c_str()))
            {
                ImGui::TextUnformatted("プレイヤーアイコン");
                ImGui::DragFloat2("位置のずれ##Icon", &layout.resultPlayerOffset[i].x, 1.0f);
                ImGui::DragFloat("拡大率##Icon", &layout.resultPlayerScale[i], 0.01f);

                ImGui::TextUnformatted("タイム");
                ImGui::DragFloat2("位置のずれ##Time", &layout.resultTimeOffset[i].x, 1.0f);
                ImGui::DragFloat("拡大率##Time", &layout.resultTimeScale[i], 0.01f);
                ImGui::DragFloat("文字の間隔##Time", &layout.resultTimeSpacing[i], 0.5f);

                ImGui::TreePop();
            }
        }
    }

    if (ImGui::CollapsingHeader("リザルト後の選択肢", ImGuiTreeNodeFlags_DefaultOpen))
    {
        ImGui::DragFloat2("位置##Select", &layout.selectBasePos.x, 1.0f);
        ImGui::DragFloat("間隔##Select", &layout.selectSpacing, 1.0f);
        ImGui::DragFloat("拡大率##Select", &layout.selectScale, 0.01f);
    }

    ImGui::PopItemWidth();

    ImGui::Separator();
    if (ImGui::Button("レイアウトをJSONに保存", ImVec2(-1, 30)))
    {
        ui.SaveLayout();
    }
#endif
}