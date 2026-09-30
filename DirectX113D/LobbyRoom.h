/**
 * @file LobbyRoom.h
 * @brief 部屋の参加者・準備状態・レースの並び順（サーバーから届いた通知の写し）
 * @details 通信はしない。届いた通知を反映し、問い合わせに答えるだけ（サーバーの MatchRoom と対になる）
 */
#pragma once
#include <cstdint>
#include <unordered_map>
#include <vector>

class LobbyRoom
{
public:
    /**
     * @brief 参加者を追加する（すでにいれば何もしない）
     * @param id 参加者のID
     */
    void AddPlayer(uint8_t id);

    /**
     * @brief 参加者を取り除く
     * @param id 参加者のID
     */
    void RemovePlayer(uint8_t id);

    /**
     * @brief 部屋にいるか
     * @param id 参加者のID
     */
    bool Contains(uint8_t id) const;

    /**
     * @brief 準備状態を記録する
     * @param id 参加者のID
     * @param isReady 準備完了か
     * @return 記録したら true（部屋にいない人は記録しない）
     */
    bool SetReady(uint8_t id, bool isReady);

    /**
     * @brief 準備状態を反転する
     * @param id 参加者のID
     * @return 反転した後の状態（部屋にいない人なら何もせず false）
     */
    bool ToggleReady(uint8_t id);

    /**
     * @brief 準備完了か
     * @param id 参加者のID
     */
    bool IsReady(uint8_t id) const;

    /// @brief 準備完了の人数
    int GetReadyCount() const;

    /**
     * @brief ホストか（サーバーと同じく、入室順の先頭）
     * @param id 参加者のID
     */
    bool IsHost(uint8_t id) const;

    /// @brief レースを始める（開始時点の並びを残し、全員の準備状態を解除する）
    void StartRace();

    /// @brief レース中か（開始の通知を受け取ったか）
    bool IsRaceStarted() const { return m_isRaceStarted; }

    /**
     * @brief レース開始時点の並び順
     * @param id 参加者のID
     * @return 0〜。いなければ -1
     */
    int GetRaceSlot(uint8_t id) const;

    /// @brief レース開始時点の人数
    size_t GetRaceRosterSize() const { return m_raceRoster.size(); }

    /**
     * @brief 再戦のロビーへ戻る（レースの並びを捨て、自分の準備だけを解除する）
     * @param myId 自分のID
     */
    void ResetForRematch(uint8_t myId);

    /// @brief すべて消す（入室し直す時）
    void Clear();

    /// @brief 入室順の参加者
    const std::vector<uint8_t>& GetPlayers() const { return m_players; }

private:
    std::vector<uint8_t> m_players;                  ///< 部屋の全員（入室順）
    std::unordered_map<uint8_t, bool> m_readyStates; ///< 準備状態
    std::vector<uint8_t> m_raceRoster;               ///< 開始時点の並び（途中で抜けてもずれない）
    bool m_isRaceStarted = false;                    ///< 開始の通知を受け取ったか
};
