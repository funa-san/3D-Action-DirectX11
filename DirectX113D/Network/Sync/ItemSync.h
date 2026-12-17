/**
 * @file ItemSync.h
 * @brief アイテムの請求をパケットにして預かり、サーバーの結果をゲームの型に直す（通信の層）
 * @details
 * 触れた時刻は、座標の sendTimeMs と同じ ToServerMs（寄せている途中の時差）でサーバー時刻に直す。
 * サーバーは座標の履歴とこの時刻を比べるので、同じ直し方にしておけば時計のずれが打ち消し合う。
 * 悪い回線の再現（人工遅延）を請求にも掛けられるよう、送る時刻が来るまで預かる（この端末の上り回線が遅い時の再現）。
 * 自分の請求が確定するまでにかかった時間も数える（取得中のゲージ 0.5 秒に収まっているかを確かめる）。
 * ソケットは知らない。送るのは窓口（MultiplayerManager）
 */
#pragma once
#include "NetworkPacket.h"
#include "Domain/Item/ItemOutcome.h"

#include <cstdint>
#include <optional>
#include <vector>

class ClockSync;

class ItemSync
{
public:
    /// @brief 自分の請求の記録（通信モニターに出す）
    struct Stats
    {
        int claimsSent = 0;         ///< 送った請求の数
        int won = 0;                ///< 取れた数
        int lost = 0;               ///< ほかの人に取られた数
        int rejected = 0;           ///< 受け付けられなかった数（その時刻に箱の近くにいなかった等）
        int decidedByTime = 0;      ///< 届いた順と時刻順で取った人が変わった結果を受け取った数（自分の請求に限らない）
        uint32_t lastConfirmMs = 0; ///< 最後に取れた時の、触れてから確定が届くまでの時間
        uint32_t maxConfirmMs = 0;  ///< その最大
        uint64_t totalConfirmMs = 0;///< 平均を出すための合計
    };

    /// @brief 預かっている請求と記録を捨てる（レースごと）
    void Reset();

    /**
     * @brief 請求を作り、送る時刻まで預かる
     * @param myId 自分のID
     * @param boxId 触れた箱
     * @param touchLocalMs 触れたローカル時刻
     * @param clock サーバーとの時計合わせ（座標の sendTimeMs と同じ直し方でサーバー時刻にする）
     * @param sendLocalMs 送るローカル時刻（悪い回線の再現をしていなければ今）
     */
    void QueueClaim(uint8_t myId, uint8_t boxId, uint32_t touchLocalMs, const ClockSync& clock, uint32_t sendLocalMs);

    /**
     * @brief 送る時刻が来た請求を取り出す
     * @param nowLocalMs 今のローカル時刻
     * @param out 取り出し先（中身を入れ替える）
     */
    void TakeDueClaims(uint32_t nowLocalMs, std::vector<PacketItemClaim>& out);

    /**
     * @brief サーバーの結果をゲームの型に直す（自分の請求への答えなら、確定までの時間も数える）
     * @param result 届いた結果
     * @param myId 自分のID
     * @param clock サーバーとの時計合わせ（戻る時刻は GO と同じく1回だけ変換するので、一番正しい推定を使う）
     * @param nowLocalMs 届いたローカル時刻
     * @return ゲームの型にした結果
     */
    ItemOutcome OnResult(const PacketItemResult& result, uint8_t myId, const ClockSync& clock, uint32_t nowLocalMs);

    const Stats& GetStats() const { return m_stats; } ///< 自分の請求の記録

private:
    /// @brief 送る時刻まで預かっている請求
    struct QueuedClaim
    {
        PacketItemClaim packet;
        uint32_t sendLocalMs = 0;
    };

    /// @brief 答えを待っている自分の請求（持ち物は1つなので、同時に1つだけ）
    struct PendingClaim
    {
        uint8_t boxId = 0;
        uint32_t touchLocalMs = 0;
    };

    std::vector<QueuedClaim> m_queue;
    std::optional<PendingClaim> m_pending;
    Stats m_stats;
};