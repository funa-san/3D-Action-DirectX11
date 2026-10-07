/**
 * @file MatchController.h
 * @brief 試合に関わる TCP のやり取り（入室・準備・開始・読み込み・ゴール・ロビーへ戻る）と、GO・着順・退出の通知
 * @details
 * 試合の状態と決まりごとは MatchRoom（通信を知らない）が持つ。
 * このクラスは「届いたパケットを MatchRoom に伝える」「MatchRoom が決めたことをパケットにして配る」をつなぐだけ
 */
#pragma once
#include <cstdint>
#include <vector>
#include "ClientIdAllocator.h"
#include "ClientSessions.h"
#include "MatchRoom.h"

class MatchController
{
public:
    /**
     * @param room 部屋と試合の状態（持ち主は GameServer）
     * @param sessions 接続中の人の一覧（送る相手を探すのに使う。持ち主は GameServer）
     */
    MatchController(MatchRoom& room, ClientSessions& sessions) : m_room(room), m_sessions(sessions) {}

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
    ClientIdAllocator m_idAllocator;

    // ---- 届いたパケット ----
    void HandleJoin(TcpSession& session, const std::vector<char>& packet);
    void HandleReady(TcpSession& session, const std::vector<char>& packet, uint64_t nowMs);
    void HandleFinishReport(TcpSession& session, const std::vector<char>& packet, uint64_t nowMs);
    void HandleLobbyReturn(const TcpSession& session);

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

    // ---- ログ ----
    void LogResult(const PacketRaceResult& result) const;       ///< 報告されたタイムと確定したタイムを並べて出す
    void LogIfReturnedToLobby(MatchPhase phaseBefore) const;     ///< レースからロビーに戻ったらログを出す
};