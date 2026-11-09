#include "RoomListUI.h"

#include <cstdio>
#include <imgui.h>

namespace
{
    const ImVec4 SELECTED_COLOR = ImVec4(1.0f, 0.85f, 0.2f, 1.0f); ///< 選んでいる行
    const ImVec4 NORMAL_COLOR = ImVec4(1.0f, 1.0f, 1.0f, 1.0f);    ///< 入れる行
    const ImVec4 DISABLED_COLOR = ImVec4(0.5f, 0.5f, 0.5f, 1.0f);  ///< 入れない行（満員・レース中）

    /**
     * @brief 1行を描く（選んでいる行は先頭に > を付けて色を変える）
     * @param isSelected 選んでいる行か
     * @param canEnter 入れる行か
     * @param text 行の文字
     */
    void DrawRow(bool isSelected, bool canEnter, const char* text)
    {
        const ImVec4 color = isSelected ? SELECTED_COLOR : (canEnter ? NORMAL_COLOR : DISABLED_COLOR);
        ImGui::TextColored(color, "%s %s", isSelected ? ">" : " ", text);
    }

    /// @brief 部屋の状態を一言で
    const char* ToStateText(const RoomSummary& room)
    {
        if (room.isRacing) return "レース中";
        if (room.memberCount >= MultiplayerManager::ROOM_CAPACITY) return "満員";
        if (room.memberCount == 0) return "だれもいません";
        return "ロビーで待っています";
    }
}

uint8_t RoomListUI::ToRoomId(int row)
{
    return (row == AUTO_ROW) ? NO_ROOM : static_cast<uint8_t>(row - 1);
}

bool RoomListUI::CanEnter(const RoomSummary& room)
{
    return !room.isRacing && room.memberCount < MultiplayerManager::ROOM_CAPACITY;
}

void RoomListUI::Draw(const std::optional<std::array<RoomSummary, ROOM_COUNT>>& rooms, int cursor, bool isEntering)
{
    const ImGuiIO& io = ImGui::GetIO();

    // 画面中央を基準に置く（通知の窓と同じ見た目）
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowBgAlpha(0.85f);

    const ImGuiWindowFlags flags =
        ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
        ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
        ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav;

    ImGui::Begin("##RoomList", nullptr, flags);
    ImGui::SetWindowFontScale(1.5f);
    ImGui::TextUnformatted("部屋を選んでください");
    ImGui::Separator();
    ImGui::Spacing();

    if (!rooms)
    {
        // 一覧は入室の直後に届く。届くまでは選ばせない
        ImGui::TextDisabled("部屋の一覧を受け取っています…");
    }
    else
    {
        DrawRow(cursor == AUTO_ROW, true, "おまかせ（空いている部屋に入る）");

        for (int i = 0; i < ROOM_COUNT; ++i)
        {
            const RoomSummary& room = (*rooms)[i];
            char text[96];
            std::snprintf(text, sizeof(text), "部屋 %d　　%d / %d 人　　%s",
                i + 1, room.memberCount, MultiplayerManager::ROOM_CAPACITY, ToStateText(room));
            DrawRow(cursor == i + 1, CanEnter(room), text);
        }
    }

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::TextDisabled("%s", isEntering ? "部屋に入っています…" : "[Up/Down] 選ぶ　[Enter] / [A] 入る　[Esc] / [B] 戻る");
    ImGui::End();
}
