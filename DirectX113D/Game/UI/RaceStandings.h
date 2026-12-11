/**
 * @file RaceStandings.h
 * @brief 左上の順位表とリザルトに出す、並びと名前を組み立てる
 * @details
 * 並べ方（SortInto）は通信も画面も知らない純粋な関数なので、テストで並びを確かめられる。
 * 集める関数（Collect・CollectPlayerNames）は、通信の窓口・他車・bot から1行ずつ集めて、並べ方に渡すだけ。
 * 描くのは StandingsHud と ResultHud
 */
#pragma once
#include "Domain/Car/RemoteCarState.h"
#include "RaceRules.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <vector>

class IRaceNetwork;
class RemoteCarManager;
class LocalBotManager;

/// @brief 左上の順位表の1行
struct StandingRow
{
    int slot = 0;          ///< 何Pか（0〜3）
    bool isMe = false;     ///< 自分の行か
    PeerLinkStats link;    ///< 相手の回線の様子（自分の行では使わない）
    bool isTimeout = false;///< 相手のパケットがしばらく届いていないか
};

/// @brief その人（1P〜4P）の名前の出し方（自分は YOU、bot は BOT 1 など）
struct PlayerName
{
    bool isBot = false; ///< ゲームの中の bot か
    int botNumber = 0;  ///< bot の番号（BOT の後ろに出す）
};

/// @brief 並べる前の1人ぶん
struct StandingsEntry
{
    StandingRow row;       ///< 順位表に出す中身
    float progress = 0.0f; ///< 進行度（周回 + 周の中の割合）
    uint8_t clientId = 0;  ///< 進行度が同じ時に並びを決める
};

/// @brief 順位表に渡すもの一式
struct StandingsView
{
    std::array<StandingRow, MAX_RACE_PLAYERS> rows{}; ///< 前から順に
    int count = 0;     ///< 人数（1人なら順位表を出さない）
    int localSlot = 0; ///< 自分が何Pか
};

namespace RaceStandings
{
    /**
     * @brief 進んでいる順に並べて rows に入れる（進行度が同じなら ID の小さい方が前。RaceManager::CalculateRank と同じ決め方）
     * @param entries 並べる人（並べ替える）
     * @param rows 入れる先（定員より多い人は入れない）
     * @return 入れた行の数
     */
    inline int SortInto(std::vector<StandingsEntry>& entries, std::array<StandingRow, MAX_RACE_PLAYERS>& rows)
    {
        std::sort(entries.begin(), entries.end(), [](const StandingsEntry& a, const StandingsEntry& b)
            {
                if (a.progress != b.progress) return a.progress > b.progress;
                return a.clientId < b.clientId;
            });

        const int count = static_cast<int>((std::min)(entries.size(), rows.size()));
        for (int i = 0; i < count; ++i) rows[i] = entries[i].row;
        return count;
    }

    /**
     * @brief 自分と他車を集めて並べる（オンラインでなければ自分だけ）
     * @param net 通信の窓口（何Pか・回線の様子）
     * @param remoteCars 他車（進行度・途絶えているか）
     * @param localProgress 自車の進行度
     * @return 順位表に渡すもの
     */
    StandingsView Collect(const IRaceNetwork& net, const RemoteCarManager& remoteCars, float localProgress);

    /**
     * @brief リザルトに出す名前を、部屋にいる人から集める（bot かどうかを調べる）
     * @param net 通信の窓口（部屋にいる人・何Pか）
     * @param bots ゲームの中の bot
     * @return 1P〜4P の名前
     */
    std::array<PlayerName, MAX_RACE_PLAYERS> CollectPlayerNames(const IRaceNetwork& net, const LocalBotManager& bots);
}
