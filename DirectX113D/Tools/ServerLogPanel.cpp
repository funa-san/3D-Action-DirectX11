#include "Tools/ServerLogPanel.h"
#include "Network/Diagnostics/ServerLogInbox.h"

#include <string>

namespace
{
    /**
     * @brief 行の内容から、目立たせる色を決める
     * @param line ログ1行
     * @param color 決めた色
     * @return 色を変えるなら true（普通の行は false）
     */
    bool PickServerLineColor(const std::string& line, ImVec4& color)
    {
        // サーバーが何かを弾いた行（不正対策・なりすまし）と、失敗は赤
        if (line.find("[Anti-Cheat]") != std::string::npos || line.find("[Security]") != std::string::npos ||
            line.find("Error") != std::string::npos)
        {
            color = ImVec4(1.0f, 0.45f, 0.45f, 1.0f);
            return true;
        }
        if (line.find("Warning") != std::string::npos)
        {
            color = ImVec4(1.0f, 0.85f, 0.35f, 1.0f);
            return true;
        }
        // 試合の進行は水色（入室・開始・ゴールなどの流れを追いやすく）
        if (line.rfind("[Match]", 0) == 0)
        {
            color = ImVec4(0.45f, 0.8f, 1.0f, 1.0f);
            return true;
        }
        return false;
    }
}

void ServerLogPanel::DrawContents(const ServerLogInbox* inbox)
{
    if (inbox == nullptr)
    {
        ImGui::TextDisabled("オフライン（ソロ）です。オンラインで入室すると、サーバーのコンソールのログがここに出ます。");
        return;
    }

    if (ImGui::Button("クリア##ServerLog")) m_clearedUpTo = inbox->GetTotalCount();
    ImGui::SameLine();
    ImGui::Checkbox("自動で一番下へ##ServerLog", &m_autoScroll);
    ImGui::SameLine();
    m_filter.Draw("絞り込み##ServerLog", 200.0f);

    ImGui::Separator();

    // 長い行は折り返さず、横スクロールで読む
    ImGui::BeginChild("ServerLogLines", ImVec2(0.0f, 0.0f), ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar);

    // ためている行の先頭が、届いた行の何番目か（古い行は捨てているので）
    const auto& lines = inbox->GetLines();
    const size_t firstIndex = inbox->GetTotalCount() - lines.size();
    for (size_t i = 0; i < lines.size(); ++i)
    {
        if (firstIndex + i < m_clearedUpTo) continue;

        const std::string& line = lines[i];
        if (!m_filter.PassFilter(line.c_str())) continue;

        ImVec4 color;
        const bool hasColor = PickServerLineColor(line, color);
        if (hasColor) ImGui::PushStyleColor(ImGuiCol_Text, color);
        ImGui::TextUnformatted(line.c_str());
        if (hasColor) ImGui::PopStyleColor();
    }

    // 一番下を見ている時だけ、新しい行に合わせて送る（上の行を読んでいる時は動かさない）
    if (m_autoScroll && ImGui::GetScrollY() >= ImGui::GetScrollMaxY())
    {
        ImGui::SetScrollHereY(1.0f);
    }
    ImGui::EndChild();
}
