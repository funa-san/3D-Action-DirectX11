#include "Engine/Debug/LogConsole.h"

#include <iostream>

namespace
{
    /**
     * @brief 行の種類に合わせて文字色を選ぶ（エラーは赤、警告は黄、デバッグ用は灰色）
     * @param line ログの1行
     * @param color 選んだ色の書き込み先
     * @return 色を変えるなら true（普通の行は false）
     */
    bool PickLineColor(const std::string& line, ImVec4& color)
    {
        if (line.find("Error") != std::string::npos)
        {
            color = ImVec4(1.0f, 0.45f, 0.45f, 1.0f);
            return true;
        }
        if (line.find("Warning") != std::string::npos)
        {
            color = ImVec4(1.0f, 0.85f, 0.35f, 1.0f);
            return true;
        }
        if (line.rfind("[Debug]", 0) == 0)
        {
            color = ImVec4(0.6f, 0.6f, 0.6f, 1.0f);
            return true;
        }
        return false;
    }
}

LogConsole& LogConsole::Instance()
{
    static LogConsole instance;
    return instance;
}

LogConsole::~LogConsole()
{
    // 先に消えても std::cout が壊れた出力先を指さないよう、必ず元に戻す
    Uninstall();
}

void LogConsole::Install()
{
    if (m_original != nullptr) return;
    m_original = std::cout.rdbuf(this);
}

void LogConsole::Uninstall()
{
    if (m_original == nullptr) return;
    std::cout.rdbuf(m_original);
    m_original = nullptr;
}

void LogConsole::Clear()
{
    std::lock_guard<std::mutex> lock(m_mutex);
    m_lines.clear();
}

LogConsole::int_type LogConsole::overflow(int_type ch)
{
    if (traits_type::eq_int_type(ch, traits_type::eof())) return traits_type::not_eof(ch);

    const char c = traits_type::to_char_type(ch);
    Append(&c, 1);
    return ch;
}

std::streamsize LogConsole::xsputn(const char* text, std::streamsize count)
{
    Append(text, count);
    return count;
}

int LogConsole::sync()
{
    return (m_original != nullptr) ? m_original->pubsync() : 0;
}

void LogConsole::Append(const char* text, std::streamsize count)
{
    // 元のコンソールにも、そのまま出す
    if (m_original != nullptr) m_original->sputn(text, count);

    std::lock_guard<std::mutex> lock(m_mutex);
    for (std::streamsize i = 0; i < count; ++i)
    {
        if (text[i] != '\n')
        {
            m_pendingLine += text[i];
            continue;
        }

        m_lines.push_back(std::move(m_pendingLine));
        m_pendingLine.clear();
        if (m_lines.size() > MAX_LINES) m_lines.pop_front();
    }
}

void LogConsole::DrawContents()
{
    if (ImGui::Button("クリア##Console")) Clear();
    ImGui::SameLine();
    ImGui::Checkbox("自動で一番下へ##Console", &m_autoScroll);
    ImGui::SameLine();
    m_filter.Draw("絞り込み##Console", 200.0f);

    ImGui::Separator();

    // 長い行は折り返さず、横スクロールで読む
    ImGui::BeginChild("ConsoleLines", ImVec2(0.0f, 0.0f), ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar);
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        for (const std::string& line : m_lines)
        {
            if (!m_filter.PassFilter(line.c_str())) continue;

            ImVec4 color;
            const bool hasColor = PickLineColor(line, color);
            if (hasColor) ImGui::PushStyleColor(ImGuiCol_Text, color);
            ImGui::TextUnformatted(line.c_str());
            if (hasColor) ImGui::PopStyleColor();
        }
    }

    // 一番下を見ている時だけ、新しい行に合わせて送る（上の行を読んでいる時は動かさない）
    if (m_autoScroll && ImGui::GetScrollY() >= ImGui::GetScrollMaxY())
    {
        ImGui::SetScrollHereY(1.0f);
    }
    ImGui::EndChild();
}
