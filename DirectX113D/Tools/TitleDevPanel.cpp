#include "Tools/TitleDevPanel.h"
#include "Engine/Graphics/Camera/CameraComponent.h"
#include "Engine/Graphics/LightingManager.h"
#include "Engine/Graphics/Effect/PostProcess.h"
#include "Engine/Graphics/GraphicsConfig.h"

#include <imgui.h>

void TitleDevPanel::Draw()
{
    m_editorPanels.BeginInspector("タイトル画面の設定");

    if (ImGui::CollapsingHeader("ライティング", ImGuiTreeNodeFlags_DefaultOpen))
    {
        LightingManager::Instance().DrawDebugGUI();
    }

    if (ImGui::CollapsingHeader("ポストプロセス", ImGuiTreeNodeFlags_DefaultOpen))
    {
        if (auto* pp = PostProcessAccess::Get())
        {
            pp->DrawDebugGUI();
        }
    }

    // ライティングとポストプロセスは graphics.json にまとめて保存する
    if (ImGui::Button("グラフィックの設定をJSONに保存", ImVec2(-1, 30)))
    {
        GraphicsConfig::Save("Asset/Config/graphics.json");
    }

    // 名前が切れないよう、スライダーは幅の55%にして残りを名前に使う
    // 同じ名前は ## の後ろで区別する（画面には ## より前だけが出る）
    ImGui::PushItemWidth(ImGui::GetContentRegionAvail().x * 0.55f);

    if (m_targets.camera && ImGui::CollapsingHeader("カメラ", ImGuiTreeNodeFlags_DefaultOpen))
    {
        DirectX::XMFLOAT3& eye = m_targets.camera->GetEye();
        DirectX::XMFLOAT3& target = m_targets.camera->GetTarget();
        ImGui::DragFloat3("視点##TitleCamera", &eye.x, 1.0f);
        ImGui::DragFloat3("注視点##TitleCamera", &target.x, 1.0f);
    }

    if (m_targets.logoPos && m_targets.logoScale && ImGui::CollapsingHeader("ロゴ", ImGuiTreeNodeFlags_DefaultOpen))
    {
        ImGui::DragFloat2("位置 (X, Y)##Logo", &m_targets.logoPos->x, 1.0f);
        ImGui::DragFloat2("拡大率##Logo", &m_targets.logoScale->x, 0.01f);
    }

    if (m_targets.buttonPos && m_targets.buttonScale && ImGui::CollapsingHeader("「PRESS A BUTTON」の表示", ImGuiTreeNodeFlags_DefaultOpen))
    {
        ImGui::DragFloat2("位置 (X, Y)##PressButton", &m_targets.buttonPos->x, 1.0f);
        ImGui::DragFloat2("拡大率##PressButton", &m_targets.buttonScale->x, 0.01f);
    }

    ImGui::PopItemWidth();

    ImGui::Separator();

    // カメラとロゴの配置は title_config.json に保存する
    if (ImGui::Button("タイトル画面の配置をJSONに保存", ImVec2(-1, 30)) && m_targets.saveLayout)
    {
        m_targets.saveLayout();
    }

    m_editorPanels.EndInspector();
    m_editorPanels.DrawConsole();
}
