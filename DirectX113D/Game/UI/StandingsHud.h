/**
 * @file StandingsHud.h
 * @brief 左上の順位表（2人以上いる時だけ。相手の行には回線の様子も出す）
 */
#pragma once
#include "Game/UI/HudPainter.h"
#include "Game/UI/GameSceneUILayout.h"
#include "Game/UI/RaceStandings.h"

#include <array>

class StandingsHud
{
public:
    /**
     * @brief 並びを更新する
     * @param rowsInOrder 前から順に、1行ずつ
     * @param count 人数（1人なら順位表を出さない）
     */
    void SetRows(const std::array<StandingRow, MAX_RACE_PLAYERS>& rowsInOrder, int count);

    /// @brief 描く
    void Draw(HudPainter& painter, const GameSceneUILayout& layout) const;

private:
    std::array<StandingRow, MAX_RACE_PLAYERS> m_rows{};
    int m_count = 0;

    /// @brief 1行の右に、相手の回線の様子（遅れの ms とロスの %）を出す
    static void DrawLinkStats(HudPainter& painter, const GameSceneUILayout& layout, const StandingRow& row, float x, float centerY);
};
