/**
 * @file MatchController.h
 * @brief 試合に関わる TCP のやり取り（入室・準備・開始・読み込み・ゴール・アイテム・ロビーへ戻る）と、GO・着順・アイテム・退出の通知
 * @details
 * 試合の状態と決まりごとは MatchRoom と ItemArbiter（どちらも通信を知らない）が持つ。
 * このクラスは「届いたパケットを MatchRoom / ItemArbiter に伝える」「決まったことをパケットにして配る」をつなぐだけ
 */
#pragma once
#include <cstdint>
#include <vector>
#include "ClientIdAllocator.h"
#include "ClientSessions.h"
#include "ItemArbiter.h"
#include "MatchRoom.h"
#include "ProgressTrail.h"

class MatchController
{
public:
    /**
     * @param room 部屋と試合の状態（持ち主は GameServer）
     * @param sessions 接続中の人の一覧（送る相手を探すのに使う。持ち主は GameServer）
     * @param trail 中継した座標の履歴（アイテムの請求を確かめるのに読む。書くのは UdpRelay。持ち主は GameServer）
     */
    MatchController(MatchRoom& room, ClientSessions& sessions, const ProgressTrail& trail)
        : m_room(room), m_sessions(sessions), m_trail(trail) {
    }

    /**
     * @brief 届いた TCP のパケットを種類ごとに処理する
     * @param session 送ってきた人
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
     * @brief 切断した人を部屋から外し、残った人に知らせる
     * @param id 切断した人の ID
     */
    void OnClientLeft(uint8_t id);

private:
    MatchRoom& m_room;
    ClientSessions& m_sessions;
    const ProgressTrail& m_trail;
    ClientIdAllocator m_idAllocator;
    ItemArbiter m_items;                         ///< アイテムの箱の取り合い（触った時刻で決める）
    std::vector<ItemDecision> m_itemDecisions;   ///< 今回決まった取り合い（毎回使い回す）
    std::vector<ItemDeferredClaim> m_deferredClaims; ///< 今回判定した、座標を待っていた請求（毎回使い回す）

    // ---- 届いたパケット ----
    void HandleJoin(TcpSession& session, const std::vector<char>& packet);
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

    // ---- 入室 ----
    /**
     * @brief 入室させ、本人には既にいる人とトークンを、既にいる人には新しい人を知らせる
     * @param session 入室する人
     * @param id 決まった ID
     * @param carParamsHash その人の車の性能のハッシュ
     */
    void Admit(TcpSession& session, uint8_t id, uint32_t carParamsHash);

    /// @brief 入室を断り、理由を送ってから切断を予約する
    void Reject(TcpSession& session, JoinRejectReason reason);

    // ---- 通知 ----
    void SendCountdownIfReady(uint64_t nowMs); ///< 全員の読み込みがそろったら（または待ち時間切れで）GO の時刻を配る
    void SendResultIfReady(uint64_t nowMs);    ///< 結果を出す時になったら、着順を配る
    void SendItemDecisions(uint64_t nowMs);    ///< 窓が閉じたアイテムの取り合いを決めて、全員に配る

    // ---- ログ ----
    void LogResult(const PacketRaceResult& result) const;    ///< 報告されたタイムと確定したタイムを並べて出す
    void LogItemSummary() const;                             ///< 1レース分の取り合いの記録を出す（窓の長さを決め直す材料）
    void LogIfReturnedToLobby(MatchPhase phaseBefore) const; ///< レースからロビーに戻ったらログを出す
};