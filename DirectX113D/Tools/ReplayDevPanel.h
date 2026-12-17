/**
 * @file ReplayDevPanel.h
 * @brief リプレイの開発用画面の中身（右の Inspector と、ゲーム画面の下のずれの確認）
 * @details ゲームの層からは IDevOverlay として見える。元は ReplayScene::DrawEditorPanels などに書いていた
 */
#pragma once
#include "Game/Debug/ReplayDebugOverlay.h"
#include "Engine/Debug/EditorPanels.h"

class ReplayDevPanel : public IDevOverlay
{
public:
    /// @param targets 画面が見たり書き換えたりするもの（どれもこの画面より長く生きる）
    explicit ReplayDevPanel(const ReplayDebugTargets& targets) : m_targets(targets) {}

    void Draw() override;
    float GetPanelWidth() const override { return m_editorPanels.GetPanelWidth(); }

private:
    ReplayDebugTargets m_targets;
    EditorPanels m_editorPanels; ///< 右の Inspector と、ゲーム画面の下のパネル（タイトル・レースと同じ並び）

    void DrawPlaybackControls(); ///< 再生の操作（Inspector の上に固定）
    void DrawCameraTab();        ///< 見る車・カメラの置き方・表示
    void DrawItemTab();          ///< アイテムの取り合いの出来事（「見る」を押されたら、その場面の少し前へ飛ぶ）
};
