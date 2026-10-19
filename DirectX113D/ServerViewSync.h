/**
 * @file ServerViewSync.h
 * @brief サーバーから返ってきた「サーバーが見ている自車」を預かり、ゲームの型に直す（通信の層）
 * @details
 * 悪い回線の再現（人工遅延・ロス）は、他車の座標と同じく受け取る側で掛けるので、反映する時刻が来るまで預かる。
 * 揺れで順番が入れ替わって届いても、古い状態に戻らないよう連番で比べる。
 * 時刻は、自車の sendTimeMs を作った時と同じ ToLocalMs で戻す（時差が変わっていなければ、送った時の物理の時刻にぴったり戻る）。
 * ソケットは知らない。受け取るのは窓口（MultiplayerManager）
 */
#pragma once
#include "NetworkPacket.h"
#include "ServerView.h"

#include <cstdint>
#include <optional>
#include <vector>

class ClockSync;

class ServerViewSync
{
public:
    /// @brief 預かっている知らせと、最新の見え方を捨てる（レースごと）
    void Reset();

    /**
     * @brief 届いた知らせを、反映する時刻まで預かる
     * @param echo 届いたパケット
     * @param applyLocalMs 反映するローカル時刻（悪い回線の再現をしていなければ今）
     */
    void Enqueue(const PacketServerEcho& echo, uint32_t applyLocalMs);

    /**
     * @brief 反映する時刻が来た知らせを当て、最新の見え方を更新する
     * @param nowLocalMs 今のローカル時刻
     * @param clock サーバーとの時計合わせ
     */
    void Update(uint32_t nowLocalMs, const ClockSync& clock);

    /// @brief 最新のサーバーの見え方（まだ届いていなければ nullopt）
    const std::optional<ServerView>& GetLatest() const { return m_latest; }

    /// @brief 弾かれたと知らされた回数（受け付け → 弾かれた、に変わった回数）
    int GetRejectedCount() const { return m_rejectedCount; }

private:
    /// @brief 反映する時刻まで預かっている知らせ
    struct QueuedEcho
    {
        PacketServerEcho packet;
        uint32_t applyLocalMs = 0;
    };

    std::vector<QueuedEcho> m_queue;   ///< 反映を待っている知らせ（少ないので、毎回全部見る）
    std::optional<ServerView> m_latest;
    uint32_t m_latestSequence = 0;     ///< 最新の見え方の連番（古い状態に戻らないように比べる）
    int m_rejectedCount = 0;

    /// @brief 1つの知らせを当てる（古ければ捨てる）
    void Apply(const PacketServerEcho& echo, uint32_t nowLocalMs, const ClockSync& clock);
};
