#include "Engine/Debug/EditorPanels.h"
#include "Engine/Debug/LogConsole.h"
#include "Engine/Graphics/ScreenLayout.h"

#include <imgui.h>
#include <string>

namespace
{
    constexpr float MIN_PANEL_WIDTH = 380.0f;        ///< 右側のパネルの最小幅
    constexpr float DEFAULT_PANEL_WIDTH = 520.0f;    ///< 初めて開いた時の幅
    constexpr float MAX_PANEL_RATIO = 0.6f;          ///< 画面の幅に対する、パネルの最大の割合
    constexpr float MIN_BOTTOM_PANEL_HEIGHT = 60.0f; ///< 下の空きがこれより低い時は下のパネルを出さない
}

void EditorPanels::BeginInspector(const char* title)
{
    const ImGuiIO& io = ImGui::GetIO();
    const float widestPanel = io.DisplaySize.x * MAX_PANEL_RATIO;
    const float maxPanelWidth = (widestPanel > MIN_PANEL_WIDTH) ? widestPanel : MIN_PANEL_WIDTH;

    // 右上を基準点にして置くと、幅が変わっても右端が画面の右端にそろう
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x, 0.0f), ImGuiCond_Always, ImVec2(1.0f, 0.0f));
    ImGui::SetNextWindowSize(ImVec2(DEFAULT_PANEL_WIDTH, io.DisplaySize.y), ImGuiCond_FirstUseEver);

    // 高さは画面いっぱいに固定し、幅だけを範囲内で変えられるようにする
    ImGui::SetNextWindowSizeConstraints(
        ImVec2(MIN_PANEL_WIDTH, io.DisplaySize.y),
        ImVec2(maxPanelWidth, io.DisplaySize.y));

    // 見出しはシーンごとに変え、識別名（### の後ろ）は全シーンで同じにする
    // （幅が imgui.ini に1つだけ保存され、シーンを切り替えてもゲーム画面の大きさが変わらない）
    const std::string label = std::string(title) + "###Inspector";
    ImGui::Begin(label.c_str(), nullptr, ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse);

    // ゲーム画面をこの左側に収めるため、今の幅（ドラッグで変えた後の幅）を覚えておく
    m_panelWidth = ImGui::GetWindowWidth();

    // 文章はパネルの右端で折り返す（説明の文が長くても、狭いパネルで切れない）
    // ウィンドウごとの設定なので、中で BeginChild する場合は、その中でももう一度呼ぶ
    ImGui::PushTextWrapPos(0.0f);
}

void EditorPanels::EndInspector()
{
    ImGui::PopTextWrapPos();
    ImGui::End();
}

void EditorPanels::DrawConsole() const
{
    DrawBottomPanel("コンソール", [] { LogConsole::Instance().DrawContents(); });
}

void EditorPanels::DrawBottomPanel(const char* title, const std::function<void()>& drawContents) const
{
    // ゲーム画面と同じ計算で、ゲーム画面の下に空いた所を求める
    const ImGuiIO& io = ImGui::GetIO();
    const ScreenLayout layout = ScreenLayout::CalculateBesidePanel(
        static_cast<UINT>(io.DisplaySize.x), static_cast<UINT>(io.DisplaySize.y), m_panelWidth);

    const float top = layout.offsetY + layout.height;
    const float height = io.DisplaySize.y - top;

    // 下に空きがほとんどない時（横長の画面など）は出さない
    if (height < MIN_BOTTOM_PANEL_HEIGHT) return;

    ImGui::SetNextWindowPos(ImVec2(0.0f, top), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(io.DisplaySize.x - m_panelWidth, height), ImGuiCond_Always);

    // 場所と大きさはゲーム画面に合わせて毎回決めるので、動かしたり保存したりしない
    constexpr ImGuiWindowFlags PANEL_FLAGS =
        ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize |
        ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings;

    // 見出しはシーンごとに変え、識別名（### の後ろ）は同じにする
    const std::string label = std::string(title) + "###BottomPanel";
    if (ImGui::Begin(label.c_str(), nullptr, PANEL_FLAGS))
    {
        drawContents();
    }
    ImGui::End();
}