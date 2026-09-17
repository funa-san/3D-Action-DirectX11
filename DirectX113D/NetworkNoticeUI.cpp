#include "NetworkNoticeUI.h"
#include "MultiplayerManager.h"

#include <imgui.h>

const char* NetworkNoticeUI::ToMessageText(ConnectionState state, JoinRejectReason reason)
{
    if (state == ConnectionState::Lost)
    {
        return "Connection to the server was lost.";
    }

    if (state == ConnectionState::Rejected)
    {
        switch (reason)
        {
        case JoinRejectReason::RoomFull:        return "The room is full.";
        case JoinRejectReason::RaceInProgress:  return "A race is in progress. Please wait until it ends.";
        case JoinRejectReason::VersionMismatch: return "Game version does not match the server.";
        }
    }

    return CONNECT_FAILED_TEXT;
}

void NetworkNoticeUI::Draw(const char* message, const char* hint)
{
    const ImGuiIO& io = ImGui::GetIO();

    // 画面中央を基準に置く
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowBgAlpha(0.85f);

    const ImGuiWindowFlags flags =
        ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
        ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
        ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav;

    ImGui::Begin("##NetworkNotice", nullptr, flags);
    ImGui::SetWindowFontScale(1.5f);
    ImGui::TextUnformatted(message);

    if (hint != nullptr)
    {
        ImGui::Spacing();
        ImGui::TextDisabled("%s", hint);
    }
    ImGui::End();
}