/**
 * @file RoomDirectory.h
 * @brief サーバーへの入室と、部屋の案内（部屋の一覧を配る・選んだ部屋に入れる・部屋を出す）
 * @details
 * 入室（Join）では ID とトークンを渡すだけで、まだどの部屋にも入れない。
 * 部屋は ROOM_COUNT 個を最初から用意し、それぞれの試合は部屋ごとの MatchController に任せる。
 * どの部屋に入れるかの判断は RoomSelector（通信を知らない）が決め、このクラスはパケットとつなぐだけ
 */
#pragma once
#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>
#include "Connection/ClientIdAllocator.h"
#include "Connection/ClientSessions.h"
#include "Room/MatchController.h"
#include "Validation/ProgressTrail.h"
#include "Room/RoomSelector.h"

class RoomDirectory
{
public:
    /**
     * @param sessions 接続中の人の一覧（持ち主は GameServer）
     * @param trail 中継した座標の履歴（各部屋のアイテムの請求を確かめるのに読む。持ち主は GameServer）
     * @param reliable 各クライアントとの RUDP（アイテムの知らせの送り方も、入室許可で伝える。持ち主は GameServer）
     * @param motion 車の動きの計算し直し（各部屋がレースごとに記録を消し、集計を出す。持ち主は GameServer）
     */
    RoomDirectory(ClientSessions& sessions, const ProgressTrail& trail, ReliableLinks& reliable, CarMotionVerifier& motion);

    // 部屋ごとの担当がこのクラスの部屋を参照で持っているので、コピーしない
    RoomDirectory(const RoomDirectory&) = delete;
    RoomDirectory& operator=(const RoomDirectory&) = delete;

    /**
     * @brief 公式の車の性能を決める（全部の部屋に同じ値。入室の時にも比べる）
     * @param carParamsHash 公式の車の性能のハッシュ
     */
    void SetOfficialCarParamsHash(uint32_t carParamsHash);

    /// @brief コースを本当に走ったかを、全部の部屋でチェックポイントを使って確かめる
    void EnableCourseCheck();

    /// @brief 公式の車の性能のハッシュ（決まっていなければ空）
    std::optional<uint32_t> GetOfficialCarParamsHash() const { return m_officialCarParamsHash; }

    /**
     * @brief 届いた TCP のパケットを処理する（入室・部屋の出入りはここで、部屋の中のことは部屋の担当へ）
     * @param session 送ってきた人
     * @param packet パケット1件（大きさは TcpSession が確かめてある）
     * @param nowMs 今の時刻
     */
    void HandlePacket(TcpSession& session, const std::vector<char>& packet, uint64_t nowMs);

    /**
     * @brief 時間で進む処理（各部屋の試合を進め、部屋の一覧が変わっていたら全員に配る）
     * @param nowMs 今の時刻
     */
    void Update(uint64_t nowMs);

    /**
     * @brief 切断した人を、いた部屋から外す
     * @param session 切断した人（一覧からは外されている）
     */
    void OnClientLeft(const TcpSession& session);

    /**
     * @brief 部屋を番号で探す（UDP で届いた進行度を渡すのに使う）
     * @return 無い番号（NO_ROOM など）なら nullptr
     */
    MatchRoom* FindRoom(uint8_t roomId);

private:
    ClientSessions& m_sessions;
    ReliableLinks& m_reliable; ///< 入室許可で、アイテムの知らせの送り方を伝える
    ClientIdAllocator m_idAllocator;
    RoomArray m_rooms;                                                       ///< 部屋の状態（添字が番号）
    std::array<std::unique_ptr<MatchController>, ROOM_COUNT> m_controllers; ///< 部屋ごとの試合の担当（m_rooms と同じ添字）
    std::optional<uint32_t> m_officialCarParamsHash;                         ///< 公式の車の性能（無ければ部屋ごとに最初の人の値）
    std::optional<PacketRoomList> m_lastSentList;                            ///< 最後に配った一覧（変わった時だけ配る）

    // ---- 届いたパケット ----
    void HandleJoin(TcpSession& session, const std::vector<char>& packet);
    void HandleRoomEnter(TcpSession& session, const std::vector<char>& packet);
    void HandleRoomLeave(TcpSession& session);

    /// @brief サーバーへの入室を断り、理由を送ってから切断を予約する
    void RejectJoin(TcpSession& session, JoinRejectReason reason);

    /// @brief 今の部屋の一覧（ヘッダー付き）
    PacketRoomList MakeRoomList() const;
};
