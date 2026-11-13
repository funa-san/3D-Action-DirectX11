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
#include "ClientSessions.h"
#include "ItemArbiter.h"
#include "MatchRoom.h"
#include "ProgressTrail.h"

class MatchController
{
public:
    /**
     * @param roomId この部屋の番号（同じ番号の部屋にいる人にだけ配る）
     * @param room 部屋と試合の状態（持ち主は RoomDirectory）
     * @param sessions 接続中の人の一覧（送る相手を探すのに使う。持ち主は GameServer）
     * @param trail 中継した座標の履歴（アイテムの請求を確かめるのに読む。書くのは UdpRelay。持ち主は GameServer）
     */
    MatchController(uint8_t roomId, MatchRoom& room, ClientSessions& sessions, const ProgressTrail& trail)
        : m_roomId(roomId), m_room(room), m_sessions(sessions), m_trail(trail) {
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
    ItemArbiter m_items;                         ///< アイテムの箱の取り合い（触った時刻で決める。部屋ごと）
    std::vector<ItemDecision> m_itemDecisions;   ///< 今回決まった取り合い（毎回使い回す）
    std::vector<ItemDeferredClaim> m_deferredClaims; ///< 今回判定した、座標を待っていた請求（毎回使い回す）

    // ---- 届いたパケット ----
    void HandleReady(TcpSession& session, const std::vector<char>& packet, uint64_t nowMs);
    void HandleFinishReport(TcpSession& session, const std::vector<char>& packet, uint64_t nowMs);
    void HandleItemClaim(TcpSession& session, const std::vector<char>& packet, uint64_t nowMs);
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

    // ---- ログ ----
    int GetRoomNumber() const { return m_roomId + 1; }       ///< ログに出す部屋の番号（人が読むので 1 から）
    void LogResult(const PacketRaceResult& result) const;    ///< 報告されたタイムと確定したタイムを並べて出す
    void LogItemSummary() const;                             ///< 1レース分の取り合いの記録を出す（窓の長さを決め直す材料）
    void LogIfReturnedToLobby(MatchPhase phaseBefore) const; ///< レースからロビーに戻ったらログを出す
};
