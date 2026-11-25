/**
 * @file LapRankHud.h
 * @brief 周回（LAP 1/3）と、右上の自分の順位
 */
#pragma once
#include "Game/UI/HudPainter.h"
#include "Game/UI/GameSceneUILayout.h"

#include <memory>

class LapRankHud
{
public:
    /// @brief 周回の数字と順位の画像を読み込む
    void Init(ID3D11Device* device);

    /// @brief 今の周回（1〜3）
    void SetLap(int currentLap);

    /// @brief 今の順位（1〜4）
    void SetRank(int rank);

    /// @brief 描く
    void Draw(HudPainter& painter, const GameSceneUILayout& layout);

private:
    std::unique_ptr<Sprite2D> m_lap;  ///< 1, 2, 3, / が横に並ぶ
    std::unique_ptr<Sprite2D> m_rank; ///< 2×2 で 1位〜4位
    int m_currentLap = 1;

    /// @brief 周回の画像から1マスを切り出す（0〜2 が 1〜3、3 が /）
    static void SetLapUV(Sprite2D* sprite, int index);
};
