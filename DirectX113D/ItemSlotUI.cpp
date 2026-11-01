#include "ItemSlotUI.h"
#include "ItemSlot.h"

#include <imgui.h>

namespace
{
    constexpr float WINDOW_WIDTH = 260.0f;   ///< 枠の幅
    constexpr float BOTTOM_MARGIN = 900.0f;  ///< 画面の下からの距離（スピードメーターと重ならない高さ）
    constexpr float NOTICE_GAP = 70.0f;      ///< 持ち物の枠から、お知らせまでの距離

    const ImVec4 YELLOW = ImVec4(1.0f, 0.84f, 0.04f, 1.0f);
    const ImVec4 RED = ImVec4(1.0f, 0.35f, 0.35f, 1.0f);
}

void ItemSlotUI::Draw(const ItemSlot& slot, uint32_t nowLocalMs, bool isBoosting)
{
    const ImGuiIO& io = ImGui::GetIO();
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y - BOTTOM_MARGIN), ImGuiCond_Always, ImVec2(0.5f, 1.0f));
    ImGui::SetNextWindowSize(ImVec2(WINDOW_WIDTH, 0.0f), ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(0.6f);

    const ImGuiWindowFlags flags =
        ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
        ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
        ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoInputs;

    ImGui::Begin("##ItemSlot", nullptr, flags);

    if (isBoosting)
    {
        ImGui::TextColored(YELLOW, "ダッシュ中！");
    }
    else
    {
        switch (slot.GetState())
        {
        case ItemSlotState::Empty:
            ImGui::TextUnformatted("アイテム：なし");
            break;

        case ItemSlotState::Picking:
            // 結果が早く届いても、ゲージは決まった時間だけ見せる（回線の速さが見た目に出ないように）
            ImGui::TextUnformatted("取得中…");
            ImGui::ProgressBar(slot.GetPickupRate(nowLocalMs), ImVec2(-1.0f, 0.0f), "");
            break;

        case ItemSlotState::Holding:
            ImGui::TextColored(YELLOW, "ダッシュ");
            ImGui::SameLine();
            ImGui::TextUnformatted("[E] / [LB] で使う");
            break;

        case ItemSlotState::Lost:
            ImGui::TextColored(RED, "取られた！");
            break;
        }
    }

    ImGui::End();
}

void ItemSlotUI::DrawDecisionNotice(int winnerSlot, int firstArrivedSlot)
{
    const ImGuiIO& io = ImGui::GetIO();
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y - BOTTOM_MARGIN - NOTICE_GAP), ImGuiCond_Always, ImVec2(0.5f, 1.0f));
    ImGui::SetNextWindowBgAlpha(0.6f);

    const ImGuiWindowFlags flags =
        ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
        ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
        ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoInputs;

    ImGui::Begin("##ItemDecisionNotice", nullptr, flags);
    ImGui::Text("届いた順なら %dP、触った時刻で ", firstArrivedSlot);
    ImGui::SameLine(0.0f, 0.0f);
    ImGui::TextColored(YELLOW, "%dP の勝ち", winnerSlot);
    ImGui::End();
}