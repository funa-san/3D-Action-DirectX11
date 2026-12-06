/**
 * @file RaceBannerHud.h
 * @brief 画面の真ん中に出す帯の演出（3,2,1・GO!・FINISH）と、画面を白く光らせる演出
 * @details エディタから、レースと関係なく演出だけを再生して見る（プレビュー）こともできる
 */
#pragma once
#include "Game/UI/HudPainter.h"
#include "Game/UI/GameSceneUILayout.h"

#include <memory>

class RaceBannerHud
{
public:
    /// @brief 数字・FINISH・帯の画像を読み込む
    void Init(ID3D11Device* device);

    /// @brief プレビューの時間を進める（毎フレーム）
    void Update(float dt);

    /**
     * @brief 3,2,1 と GO! を描く
     * @param painter HUD の共通の描き方
     * @param layout HUD の配置
     * @param state レースの状態（1: Countdown、2: Go。それ以外は描かない）
     * @param timer Countdown では 2.99→0、Go では 0→-1
     */
    void DrawCountdown(HudPainter& painter, const GameSceneUILayout& layout, int state, float timer);

    /// @brief FINISH を描く（timer はゴール後の残り時間。3.0→0.0）
    void DrawGoal(HudPainter& painter, const GameSceneUILayout& layout, float timer);

    /// @brief プレビュー中の演出を描く（レースの状態と関係なく）
    void DrawPreviews(HudPainter& painter, const GameSceneUILayout& layout);

    void StartCountdownPreview(); ///< 3,2,1・GO! のプレビューを始める
    void StartGoalPreview();      ///< FINISH のプレビューを始める

private:
    std::unique_ptr<Sprite2D> m_countdown; ///< 上の段に 3, 2, 1、下の段に GO!
    std::unique_ptr<Sprite2D> m_goal;      ///< FINISH
    std::unique_ptr<Sprite2D> m_band;      ///< 帯（中心で傾ける）

    float m_previewCountdownTimer = -2.0f;
    bool m_isCountdownPreview = false;
    float m_previewGoalTimer = -1.0f;
    bool m_isGoalPreview = false;

    /**
     * @brief 帯（中心で傾ける）
     * @param layout HUD の配置
     * @param alpha 不透明度
     * @param openRate 横に開いた割合（0〜1。真ん中から開く）
     * @param offsetX 横へずらす量（ゆっくり流す）
     * @param offsetY 縦へずらす量（数字が変わった時に揺らす）
     * @param squash 縦の割合（0〜1。閉じる時に縮める）
     */
    void DrawBand(const GameSceneUILayout& layout, float alpha, float openRate, float offsetX, float offsetY, float squash);

    /// @brief 画面全体を白く光らせる（GO! とゴールの瞬間）
    static void DrawFlash(HudPainter& painter, float alpha);
};
