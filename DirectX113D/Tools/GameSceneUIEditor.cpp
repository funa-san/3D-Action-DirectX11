#include "Tools/GameSceneUIEditor.h"
#include "Game/UI/GameSceneUI.h"
#include "Game/UI/GameSceneUILayout.h"

#include <imgui.h>
#include <string>

void GameSceneUIEditor::Draw(GameSceneUI& ui)
{
#if defined(_DEBUG) || defined(DRIFT_DEV_TOOLS)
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
        ImGui::DragFloat2("中心##Meter", &layout.meterPos.x, 1.0f);
        ImGui::DragFloat("拡大率##Meter", &layout.meterScale, 0.005f, 0.1f, 2.0f);
        ImGui::TextDisabled("下の位置と大きさは文字盤の上での値（拡大率と一緒に伸び縮みする）");
        ImGui::DragFloat2("数字の位置##Meter", &layout.meterDigitOffset.x, 0.5f);
        ImGui::DragFloat("数字の大きさ##Meter", &layout.meterDigitScale, 0.005f, 0.05f, 2.0f);
        ImGui::DragFloat("数字の間隔##Meter", &layout.meterDigitAdvance, 0.005f, 0.3f, 1.5f);
        ImGui::DragFloat2("「km/h」の位置##Meter", &layout.meterUnitOffset.x, 0.5f);
        ImGui::DragFloat("「km/h」の大きさ##Meter", &layout.meterUnitScale, 0.005f, 0.05f, 2.0f);
        ImGui::DragFloat("針が追いつく時間（秒）##Meter", &layout.meterNeedleSmoothSec, 0.005f, 0.0f, 0.5f);

        // レース外でも見た目を合わせられるように、好きな速さで出す
        bool isPreviewing = ui.IsMeterPreviewActive();
        if (ImGui::Checkbox("プレビュー（レース外でも出す）##Meter", &isPreviewing))
        {
            ui.SetMeterPreviewActive(isPreviewing);
        }
        if (isPreviewing)
        {
            ImGui::SliderFloat("プレビューの速さ##Meter", &ui.MeterPreviewSpeed(), 0.0f, 220.0f, "%.0f km/h");
        }
    }

    if (ImGui::CollapsingHeader("順位表示", ImGuiTreeNodeFlags_DefaultOpen))
    {
        ImGui::DragFloat2("位置##Rank", &layout.rankPos.x, 1.0f);
        ImGui::DragFloat("拡大率##Rank", &layout.rankScale, 0.01f);
    }

    if (ImGui::CollapsingHeader("カウントダウン", ImGuiTreeNodeFlags_DefaultOpen))
    {
        ImGui::DragFloat2("中心（帯の中心と同じにする）##Countdown", &layout.countdownPos.x, 1.0f);
        ImGui::DragFloat("拡大率##Countdown", &layout.countdownBaseScale, 0.01f);
        ImGui::DragFloat2("「GO!」の中心からのずれ##Countdown", &layout.goOffset.x, 1.0f);

        // ボタンを押すとUIのプレビュー再生が始まる
        if (ImGui::Button("カウントダウンを再生", ImVec2(-1, 30)))
        {
            ui.StartCountdownPreview();
        }
    }

    if (ImGui::CollapsingHeader("ゴール演出", ImGuiTreeNodeFlags_DefaultOpen))
    {
        ImGui::DragFloat2("中心（帯の中心と同じにする）##Goal", &layout.goalPos.x, 1.0f);
        ImGui::DragFloat("拡大率##Goal", &layout.goalScale, 0.01f);
        ImGui::DragFloat2("中心からのずれ##Goal", &layout.goalOffset.x, 1.0f);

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

    if (ImGui::CollapsingHeader("板・帯・順位表（UI2）", ImGuiTreeNodeFlags_DefaultOpen))
    {
        ImGui::SliderFloat("板の濃さ##UI2", &layout.plateAlpha, 0.0f, 1.0f);
        ImGui::DragFloat("小さな文字の大きさ##UI2", &layout.labelScale, 0.01f);

        ImGui::SeparatorText("周回の板");
        ImGui::DragFloat2("位置##LapPlate", &layout.lapPlatePos.x, 1.0f);
        ImGui::DragFloat2("大きさ##LapPlate", &layout.lapPlateScale.x, 0.01f);
        ImGui::DragFloat2("「LAP」の位置##LapPlate", &layout.lapLabelPos.x, 1.0f);

        ImGui::SeparatorText("順位の板");
        ImGui::DragFloat2("位置##RankPlate", &layout.rankPlatePos.x, 1.0f);
        ImGui::DragFloat2("大きさ##RankPlate", &layout.rankPlateScale.x, 0.01f);

        ImGui::SeparatorText("順位表（左上）");
        ImGui::DragFloat2("1行目の位置##Standings", &layout.standingsPos.x, 1.0f);
        ImGui::DragFloat("行の間隔##Standings", &layout.standingsRowSpacing, 0.5f);
        ImGui::DragFloat("右へずらす量##Standings", &layout.standingsRowShift, 0.5f);
        ImGui::DragFloat2("板の大きさ##Standings", &layout.standingsPlateScale.x, 0.01f);
        ImGui::DragFloat("数字の大きさ##Standings", &layout.standingsDigitScale, 0.01f);
        ImGui::DragFloat("P の札の大きさ##Standings", &layout.standingsChipScale, 0.01f);
        ImGui::DragFloat("回線の様子の位置##Standings", &layout.standingsLinkX, 1.0f);
        ImGui::DragFloat("回線の様子の大きさ##Standings", &layout.standingsTextScale, 0.01f);

        ImGui::SeparatorText("アイテム（左下）");
        ImGui::DragFloat2("板の位置##Item", &layout.itemPos.x, 1.0f);
        ImGui::DragFloat2("板の大きさ##Item", &layout.itemPlateScale.x, 0.01f);
        ImGui::DragFloat("枠の大きさ##Item", &layout.itemIconScale, 0.01f);
        ImGui::DragFloat("文字の大きさ##Item", &layout.itemTextScale, 0.01f);
        ImGui::DragFloat2("お知らせの位置##Item", &layout.itemNoticeOffset.x, 1.0f);

        ImGui::SeparatorText("先読みの見比べ（F3）");
        ImGui::DragFloat2("上の真ん中##Compare", &layout.comparePos.x, 1.0f);
        ImGui::DragFloat("文字の大きさ##Compare", &layout.compareScale, 0.01f);

        ImGui::SeparatorText("カウントダウンとゴールの帯");
        ImGui::DragFloat2("中心##Band", &layout.bandPos.x, 1.0f);
        ImGui::DragFloat2("大きさ##Band", &layout.bandScale.x, 0.01f);
        ImGui::DragFloat("傾き（度）##Band", &layout.bandRotationDeg, 0.1f);

        ImGui::SeparatorText("リザルト");
        ImGui::SliderFloat("後ろを暗くする量##Result", &layout.resultDimAlpha, 0.0f, 1.0f);
        ImGui::DragFloat2("名前（YOU / BOT）の位置のずれ##Result", &layout.resultYouOffset.x, 1.0f);
    }

    ImGui::PopItemWidth();

    ImGui::Separator();
    if (ImGui::Button("レイアウトをJSONに保存", ImVec2(-1, 30)))
    {
        ui.SaveLayout();
    }
#endif
}