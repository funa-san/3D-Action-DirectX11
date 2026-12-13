#include "Game/UI/NetworkNoticeUI.h"
#include "Network/Session/ServerConnection.h"

#include <imgui.h>

const char* NetworkNoticeUI::ToMessageText(ConnectionState state, JoinRejectReason reason)
{
    if (state == ConnectionState::Lost)
    {
        return "サーバーとの接続が切れました。";
    }

    if (state == ConnectionState::Rejected)
    {
        switch (reason)
        {
        case JoinRejectReason::RoomFull:            return "部屋が満員です。";
        case JoinRejectReason::RaceInProgress:      return "レース中のため入れません。終わるまでお待ちください。";
        case JoinRejectReason::VersionMismatch:     return "ゲームのバージョンがサーバーと合っていません。";
        case JoinRejectReason::CarSettingsMismatch: return "車の設定（car_physics.json）がこの部屋の設定と違うため入れません。";
        case JoinRejectReason::CourseMismatch:      return "コース（map.json）がサーバーのコースと違うため入れません。";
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