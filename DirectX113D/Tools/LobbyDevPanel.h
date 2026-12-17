/**
 * @file LobbyDevPanel.h
 * @brief ロビーの開発用画面の中身（右の Inspector と、ゲーム画面の下のコンソール）
 * @details ゲームの層からは IDevOverlay として見える。元は LobbyUIManager::DrawImGui に書いていた
 */
#pragma once
#include "Game/Debug/LobbyDebugOverlay.h"
#include "Engine/Debug/EditorPanels.h"

class LobbyDevPanel : public IDevOverlay
{
public:
    /// @param targets 画面が見たり書き換えたりするもの（どれもこの画面より長く生きる）
    explicit LobbyDevPanel(const LobbyDebugTargets& targets) : m_targets(targets) {}

    void Draw() override;
    float GetPanelWidth() const override { return m_editorPanels.GetPanelWidth(); }

private:
    LobbyDebugTargets m_targets;
    EditorPanels m_editorPanels; ///< 右側の設定パネルと、ゲーム画面の下のコンソール

    void DrawLobbyState(); ///< モード選択・部屋・準備の状態
    void DrawLayout();     ///< UI の配置
};
