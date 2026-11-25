/**
 * @file CompareHud.h
 * @brief 上の真ん中の、先読みの見比べ（F3 の時だけ。今の方式と、本当の位置とのずれ）
 */
#pragma once
#include "Game/UI/HudPainter.h"
#include "Game/UI/GameSceneUILayout.h"
#include "Game/RemoteCar/PredictionCompareView.h"

class CompareHud
{
public:
    /// @brief 出すもの（見比べ中でなければ何も描かない）
    void SetView(const PredictionCompareView& view) { m_view = view; }

    /// @brief 描く
    void Draw(HudPainter& painter, const GameSceneUILayout& layout) const;

private:
    PredictionCompareView m_view;
};
