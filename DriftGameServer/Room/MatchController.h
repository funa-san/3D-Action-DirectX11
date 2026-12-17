/**
 * @file MatchController.h
 * @brief 1部屋分の試合の TCP のやり取り（部屋に入る・準備・開始・読み込み・ゴール・アイテム・ロビーへ戻る）と、GO・着順・アイテム・退出の通知
 * @details
 * 試合の状態と決まりごとは MatchRoom と ItemArbiter（どちらも通信を知らない）が持つ。
 * このクラスは「届いたパケットを MatchRoom / ItemArbiter に伝える」「決まったことをパケットにして、同じ部屋の人に配る」をつなぐだけ。
 * 部屋の数だけ作り、サーバーへの入室と部屋の選び方は RoomDirectory が受け持つ
 */
#pragma once
#include <cstdint>
#include <vector>
#include "Validation/CarMotionVerifier.h"
#include "Connection/ClientSessions.h"
#include "Item/ItemArbiter.h"
#include "Room/MatchRoom.h"
#include "Item/OilRegistry.h"
#include "Validation/ProgressTrail.h"
#include "Connection/ReliableLinks.h"

class MatchController
{
public:
    /**
     * @param roomId この部屋の番号（同じ番号の部屋にいる人にだけ配る）
     * @param room 部屋と試合の状態（持ち主は RoomDirectory）
     * @param sessions 接続中の人の一覧（送る相手を探すのに使う。持ち主は GameServer）
     * @param trail 中継した座標の履歴（アイテムの請求を確かめるのに読む。書くのは UdpRelay。持ち主は GameServer）
     * @param reliable 各クライアントとの RUDP（アイテムの知らせを送る。持ち主は GameServer）
     * @param motion 車の動きの計算し直し（GO の前に記録を消し、結果を出す時に集計をログに出す。書くのは UdpRelay。持ち主は GameServer）
     */
    MatchController(uint8_t roomId, MatchRoom& room, ClientSessions& sessions, const ProgressTrail& trail, ReliableLinks& reliable,
        CarMotionVerifier& motion)
        : m_roomId(roomId), m_room(room), m_sessions(sessions), m_trail(trail), m_reliable(reliable), m_motion(motion) {
    }

    /**
     * @brief この部屋にいる人から届いた TCP のパケットを種類ごとに処理する
     * @param session 送ってきた人（この部屋にいることは RoomDirectory が確かめてある）
     * @param packet パケット1件（大きさは TcpSession が確かめてある）
     * @param nowMs 今の時刻
     */
    void HandlePacket(TcpSession& session, const std::vector<char>& packet, uint64_t nowMs);

    /**
     * @brief 時間で進む処理（全員の読み込みがそろったら GO の時刻を、結果が出たら着順を配る）
     * @param nowMs 今の時刻
     */
    void Update(uint64_t nowMs);

    /**
     * @brief 部屋に入れ、本人には既にいる人と準備状態を、既にいる人には新しい人を知らせる
     * @details 入れるかどうかは、呼ぶ前に RoomSelector で確かめておく
     * @param session 入る人（部屋の番号は呼ぶ側が付ける）
     */
    void Admit(TcpSession& session);

    /**
     * @brief 部屋から外し、残った人に知らせる（部屋を出た時も、切断した時も）
     * @param id 出た人の ID
     */
    void RemoveMember(uint8_t id);

private:
    uint8_t m_roomId;
    MatchRoom& m_room;
    ClientSessions& m_sessions;
    const ProgressTrail& m_trail;
    ReliableLinks& m_reliable;                   ///< アイテムの知らせを RUDP で送る（TCP で比べる時は使わない）
    CarMotionVerifier& m_motion;                 ///< 車の動きの計算し直し（レースごとに消して、集計を出す）
    ItemArbiter m_items;                         ///< アイテムの箱の取り合い（触った時刻で決める。部屋ごと）
    std::vector<ItemDecision> m_itemDecisions;   ///< 今回決まった取り合い（毎回使い回す）
    std::vector<ItemDeferredClaim> m_deferredClaims; ///< 今回判定した、座標を待っていた請求（毎回使い回す）
    OilRegistry m_oils;                          ///< 誰が何を持っているかと、置かれたオイル（部屋ごと）

    // ---- 届いたパケット ----
    void HandleReady(TcpSession& session, const std::vector<char>& packet, uint64_t nowMs);
    void HandleFinishReport(TcpSession& session, const std::vector<char>& packet, uint64_t nowMs);
    void HandleItemClaim(TcpSession& session, const std::vector<char>& packet, uint64_t nowMs);
    void HandleOilPlace(TcpSession& session, const std::vector<char>& packet, uint64_t nowMs); ///< オイルを持っていれば受け付け、番号を付けて部屋の全員に配る
    void HandleOilHit(TcpSession& session, const std::vector<char>& packet, uint64_t nowMs);   ///< そのオイルがその時刻に効いていたら、部屋の全員に知らせる
    void HandleLobbyReturn(const TcpSession& session);

    /**
     * @brief 受け付けなかった請求なら、本人に「誰も取っていない」を返す（仮に取った表示を取り消してもらう）
     * @param session 請求した人
     * @param boxId 箱の番号
     * @param status 請求をどう扱ったか
     */
    void ReplyIfRejected(TcpSession& session, uint8_t boxId, ItemClaimStatus status);

    // ---- 通知 ----
    void SendCountdownIfReady(uint64_t nowMs); ///< 全員の読み込みがそろったら（または待ち時間切れで）GO の時刻を配る
    void SendResultIfReady(uint64_t nowMs);    ///< 結果を出す時になったら、着順を配る
    void SendItemDecisions(uint64_t nowMs);    ///< 窓が閉じたアイテムの取り合いを決めて、全員に配る

    /// @brief この部屋にいる全員へ TCP で送る
    template <typename T>
    void Broadcast(const T& packet, const TcpSession* exclude = nullptr) { m_sessions.BroadcastToRoom(m_roomId, packet, exclude); }

    /**
     * @brief アイテムの知らせを1人に送る（起動引数で決めた方法で。ふだんは RUDP）
     * @param session 送る相手
     * @param packet 知らせ
     */
    template <typename T>
    void SendItemMessage(TcpSession& session, const T& packet)
    {
        if (m_reliable.GetItemTransport() == ItemTransport::Rudp) m_reliable.Send(session.GetId(), &packet, sizeof(T));
        else session.Send(packet);
    }

    /// @brief アイテムの知らせを、この部屋にいる全員へ送る
    template <typename T>
    void BroadcastItemMessage(const T& packet)
    {
        for (const auto& session : m_sessions.GetAll())
        {
            if (!session->IsJoined() || session->ShouldClose() || session->GetRoomId() != m_roomId) continue;
            SendItemMessage(*session, packet);
        }
    }

    // ---- ログ ----
    int GetRoomNumber() const { return m_roomId + 1; }       ///< ログに出す部屋の番号（人が読むので 1 から）
    void LogResult(const PacketRaceResult& result) const;    ///< 報告されたタイムと確定したタイムを並べて出す
    void LogItemSummary() const;                             ///< 1レース分の取り合いの記録を出す（窓の長さを決め直す材料）
    void LogMotionSummary() const;                           ///< 1レース分の、計算し直した車の動きのずれを出す（許す量を決める材料）
    void LogIfReturnedToLobby(MatchPhase phaseBefore) const; ///< レースからロビーに戻ったらログを出す
};
