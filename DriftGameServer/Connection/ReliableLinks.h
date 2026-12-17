/**
 * @file ReliableLinks.h
 * @brief サーバーと各クライアントの間の RUDP（相手ごとに1本。番号と確認と送り直しは ReliableChannel）
 * @details
 * 部屋の担当（MatchController）は、相手の ID を指定して知らせを預けるだけ。
 * 実際に UDP で送るのは、送り先を知っている UdpRelay（毎ティック CollectOutgoing で取り出して送る）。
 * アイテムの知らせを RUDP と TCP のどちらで送るかも、ここが覚えている（起動引数で決まり、入室許可でクライアントにも伝える）
 */
#pragma once
#include <cstddef>
#include <cstdint>
#include <unordered_map>
#include <vector>
#include "Connection/Packet.h"
#include "ReliableChannel.h"

class ReliableLinks
{
public:
    /// @brief 1人ぶんの送るデータグラム
    struct Outgoing
    {
        uint8_t clientId = 0;
        ReliableChannel::Outgoing datagram;
    };

    /// @brief アイテムの知らせの送り方を決める（起動時に1回）
    void SetItemTransport(ItemTransport transport) { m_itemTransport = transport; }

    /// @brief アイテムの知らせの送り方
    ItemTransport GetItemTransport() const { return m_itemTransport; }

    /**
     * @brief 知らせを預ける（次の CollectOutgoing で送る）
     * @param clientId 送る相手
     * @param data 知らせ（ヘッダーから始まるパケット1つ。MAX_RELIABLE_PAYLOAD まで）
     * @param size その大きさ
     */
    void Send(uint8_t clientId, const void* data, size_t size);

    /**
     * @brief 届いたデータグラムの番号と確認を処理する
     * @param clientId 送ってきた人（本人確認は済んでいる）
     * @param head 届いた頭
     * @param nowMs 今の時刻
     * @return 初めて届いた知らせなら true（中身を部屋の担当に渡す）
     */
    bool OnReceive(uint8_t clientId, const PacketReliable& head, uint64_t nowMs);

    /**
     * @brief 今送るデータグラムを、全員分取り出す（初めて・送り直し・確認だけ）
     * @param nowMs 今の時刻
     * @param out 送るもの（中身を入れ替える）
     */
    void CollectOutgoing(uint64_t nowMs, std::vector<Outgoing>& out);

    /// @brief 切断した人の記録を消す（同じ ID で入り直したら、番号を数え直す）
    void Forget(uint8_t clientId) { m_channels.erase(clientId); }

    /// @brief その人との RUDP の記録（無ければ nullptr）
    const ReliableChannel* Find(uint8_t clientId) const;

private:
    std::unordered_map<uint8_t, ReliableChannel> m_channels;
    std::vector<ReliableChannel::Outgoing> m_scratch; ///< 1人分を取り出す作業用（毎回使い回す）
    ItemTransport m_itemTransport = ItemTransport::Rudp;
};
