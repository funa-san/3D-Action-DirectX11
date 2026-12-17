/**
 * @file TitleDevPanel.h
 * @brief タイトル画面の開発用画面の中身（右の Inspector と、ゲーム画面の下のコンソール）
 * @details ゲームの層からは IDevOverlay として見える。元は TitleScene::Update の中に書いていた
 */
#pragma once
#include "Game/Debug/TitleDebugOverlay.h"
#include "Engine/Debug/EditorPanels.h"

class TitleDevPanel : public IDevOverlay
{
public:
    /// @param targets 画面が見たり書き換えたりするもの（どれもこの画面より長く生きる）
    explicit TitleDevPanel(const TitleDebugTargets& targets) : m_targets(targets) {}

    void Draw() override;
    float GetPanelWidth() const override { return m_editorPanels.GetPanelWidth(); }

private:
    TitleDebugTargets m_targets;
    EditorPanels m_editorPanels; ///< 右側の設定パネルと、ゲーム画面の下のコンソール
};
