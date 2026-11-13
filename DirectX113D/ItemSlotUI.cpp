#include "ItemSlotUI.h"
#include "ItemSlot.h"
#include "ScreenLayout.h"

#include <imgui.h>

namespace
{
    // 位置と大きさは内部解像度（1280x720）で決める。左下の周回数・右下の順位と重ならない、下の真ん中に置く
    constexpr float SLOT_CENTER_X = ScreenLayout::VIRTUAL_WIDTH * 0.5f; ///< 枠の中心の X
    constexpr float SLOT_BOTTOM_Y = 690.0f;                              ///< 枠の下端の Y
    constexpr float WINDOW_WIDTH = 260.0f;                               ///< 枠の幅
    constexpr float NOTICE_GAP = 60.0f;                                  ///< 持ち物の枠の下端から、お知らせの下端まで

    const ImVec4 YELLOW = ImVec4(1.0f, 0.84f, 0.04f, 1.0f);
    const ImVec4 RED = ImVec4(1.0f, 0.35f, 0.35f, 1.0f);

    /// @brief 内部解像度の座標を、ImGui の画面の座標（黒帯を含むウィンドウ全体）に直す
    ImVec2 ToScreen(const ScreenLayout& layout, float x, float y)
    {
        return ImVec2(layout.offsetX + x * layout.scale, layout.offsetY + y * layout.scale);
    }
}

void ItemSlotUI::Draw(const ItemSlot& slot, uint32_t nowLocalMs, bool isBoosting, const ScreenLayout& layout)
{
    ImGui::SetNextWindowPos(ToScreen(layout, SLOT_CENTER_X, SLOT_BOTTOM_Y), ImGuiCond_Always, ImVec2(0.5f, 1.0f));
    ImGui::SetNextWindowSize(ImVec2(WINDOW_WIDTH * layout.scale, 0.0f), ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(0.6f);

    // 幅は上で決めた値のまま、高さだけ中身に合わせる（AlwaysAutoResize だと幅も中身に合わせて変わってしまう）
    const ImGuiWindowFlags flags =
        ImGuiWindowFlags_NoDecoration |
        ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
        ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoInputs;

    ImGui::Begin("##ItemSlot", nullptr, flags);

    // 文字もゲーム画面の倍率に合わせる（2D の HUD と同じく、画面が大きいほど大きく出す）
    ImGui::SetWindowFontScale(layout.scale);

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

void ItemSlotUI::DrawDecisionNotice(int winnerSlot, int firstArrivedSlot, const ScreenLayout& layout)
{
    ImGui::SetNextWindowPos(ToScreen(layout, SLOT_CENTER_X, SLOT_BOTTOM_Y - NOTICE_GAP), ImGuiCond_Always, ImVec2(0.5f, 1.0f));
    ImGui::SetNextWindowBgAlpha(0.6f);

    const ImGuiWindowFlags flags =
        ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
        ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
        ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoInputs;

    ImGui::Begin("##ItemDecisionNotice", nullptr, flags);
    ImGui::SetWindowFontScale(layout.scale);
    ImGui::Text("届いた順なら %dP、触った時刻で ", firstArrivedSlot);
    ImGui::SameLine(0.0f, 0.0f);
    ImGui::TextColored(YELLOW, "%dP の勝ち", winnerSlot);
    ImGui::End();
}