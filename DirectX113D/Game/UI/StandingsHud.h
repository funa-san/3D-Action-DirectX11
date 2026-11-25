/**
 * @file StandingsHud.h
 * @brief 左上の順位表（2人以上いる時だけ。相手の行には回線の様子も出す）
 */
#pragma once
#include "Game/UI/HudPainter.h"
#include "Game/UI/GameSceneUILayout.h"
#include "Domain/Car/RemoteCarState.h"

#include <array>

/// @brief 左上の順位表の1行
struct StandingRow
{
    int slot = 0;          ///< 何Pか（0〜3）
    bool isMe = false;     ///< 自分の行か
    PeerLinkStats link;    ///< 相手の回線の様子（自分の行では使わない）
    bool isTimeout = false;///< 相手のパケットがしばらく届いていないか
};

class StandingsHud
{
public:
    /**
     * @brief 並びを更新する
     * @param rowsInOrder 前から順に、1行ずつ
     * @param count 人数（1人なら順位表を出さない）
     */
    void SetRows(const std::array<StandingRow, 4>& rowsInOrder, int count);

    /// @brief 描く
    void Draw(HudPainter& painter, const GameSceneUILayout& layout) const;

private:
    std::array<StandingRow, 4> m_rows{};
    int m_count = 0;

    /// @brief 1行の右に、相手の回線の様子（遅れの ms とロスの %）を出す
    static void DrawLinkStats(HudPainter& painter, const GameSceneUILayout& layout, const StandingRow& row, float x, float centerY);
};
