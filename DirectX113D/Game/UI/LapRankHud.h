/**
 * @file LapRankHud.h
 * @brief 右上の自分の順位（大きく）と、その下の周回（LAP 1/3）
 *
 * どちらも画面の右端に付けた黒い板の上に描き、板の左の斜めの辺に色の線を付ける。
 * 順位の線は順位の色（金・銀・銅・灰）にして、数字を読まなくても色で今の順位が分かるようにする。
 * 最後の周は、周の数字を赤くして知らせる。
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
    int m_rankIndex = 0; ///< 今の順位 - 1（線の色を選ぶ）

    /// @brief 周回の画像から1マスを切り出す（0〜2 が 1〜3、3 が /）
    static void SetLapUV(Sprite2D* sprite, int index);

    /// @brief 画面の右端に付ける板と、その左の斜めの辺に沿う色の線を描く
    static void DrawRightPlate(HudPainter& painter, const DirectX::XMFLOAT2& pos, const DirectX::XMFLOAT2& scale,
        float plateAlpha, const HudRgb& accent);
};
