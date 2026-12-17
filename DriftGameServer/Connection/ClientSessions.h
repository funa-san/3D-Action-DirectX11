/**
 * @file ClientSessions.h
 * @brief 接続中のクライアントの一覧（受け付け・受信・生存確認・切断・まとめて送る）
 * @details
 * 1人分の送受信は TcpSession が受け持ち、このクラスは「全員をどう扱うか」だけを持つ。
 * 届いたパケットの中身は知らない（読んだパケットは呼び出し側の関数に渡す）
 */
#pragma once
#include "Connection/SocketPlatform.h"
#include <cstdint>
#include <functional>
#include <memory>
#include <vector>
#include "Connection/TcpSession.h"

class ClientSessions
{
public:
    using SessionList = std::vector<std::unique_ptr<TcpSession>>;

    /// @brief 届いたパケットを1件ずつ受け取る関数
    using PacketHandler = std::function<void(TcpSession& session, const std::vector<char>& packet)>;

    /// @brief 切断した人を1人ずつ受け取る関数（一覧から外した後に呼ぶ）
    using ClosedHandler = std::function<void(const TcpSession& session)>;

    static constexpr size_t MAX_CONNECTIONS = 16;            ///< 同時接続数の上限（select で見張れる数には限りがある）
    static constexpr uint64_t HEARTBEAT_INTERVAL_MS = 1000;  ///< 生存確認を送る間隔
    static constexpr uint64_t CONNECTION_TIMEOUT_MS = 10000; ///< 何も届かなければ切断とみなす時間
    static constexpr uint64_t JOIN_TIMEOUT_MS = 5000;        ///< 接続してから Join を待つ上限

    /**
     * @brief 新しい接続を一覧に加える（多すぎる時は断って閉じる）
     * @param clientSocket 受け取ったソケット（持ち主はこのクラスになる）
     * @param peerIpV4 相手の IPv4 アドレス
     * @param nowMs 今の時刻
     */
    void Add(SOCKET clientSocket, uint32_t peerIpV4, uint64_t nowMs);

    /**
     * @brief select で見張るソケットを登録する（送り残しがある相手は、書き込めるようになったかも見る）
     * @param readfds 読めるようになったかを見張るソケットの集まり（ここに足す）
     * @param writefds 書き込めるようになったかを見張るソケットの集まり（ここに足す）
     * @param maxSocket 登録したソケットの番号の最大（Linux の select に渡す数を求めるため、大きければ書き換える）
     */
    void AddToFdSets(fd_set& readfds, fd_set& writefds, SOCKET& maxSocket) const;

    /**
     * @brief 届いたデータを読んでパケットごとに onPacket を呼び、送り残しを送る
     * @details 1人の異常（切断・壊れたパケット）は、その人だけ切断を予約してサーバー全体は止めない
     * @param readfds select で読めると分かったソケット
     * @param writefds select で書けると分かったソケット
     * @param nowMs 今の時刻
     * @param onPacket パケットを受け取る関数
     */
    void ReceiveAndFlush(const fd_set& readfds, const fd_set& writefds, uint64_t nowMs, const PacketHandler& onPacket);

    /**
     * @brief 生存確認を送り、来るべきものが来ない人の切断を予約する
     * @param nowMs 今の時刻
     */
    void UpdateTimeouts(uint64_t nowMs);

    /**
     * @brief 切断を予約された人を一覧から外し、1人ずつ onClosed に知らせる
     * @details 知らせる途中の送信失敗で別の人の切断が決まることもあるので、無くなるまで繰り返す
     * @param onClosed 切断した人を受け取る関数
     */
    void RemoveClosed(const ClosedHandler& onClosed);

    /**
     * @brief 入室済みの人を ID で探す
     * @return 見つからなければ nullptr
     */
    TcpSession* FindJoined(uint8_t id);

    /// @brief 接続中の全員（入室前の人も含む）
    const SessionList& GetAll() const { return m_sessions; }

    /**
     * @brief 入室済みの全員へ TCP で送る
     * @param packet 送るパケット
     * @param exclude 送らない相手（nullptr なら全員）
     */
    template <typename T>
    void BroadcastToJoined(const T& packet, const TcpSession* exclude = nullptr)
    {
        for (auto& session : m_sessions)
        {
            if (!session->IsJoined() || session->ShouldClose() || session.get() == exclude) continue;
            session->Send(packet);
        }
    }

    /**
     * @brief 同じ部屋にいる全員へ TCP で送る（ほかの部屋の人には届かない）
     * @param roomId 部屋の番号
     * @param packet 送るパケット
     * @param exclude 送らない相手（nullptr なら全員）
     */
    template <typename T>
    void BroadcastToRoom(uint8_t roomId, const T& packet, const TcpSession* exclude = nullptr)
    {
        for (auto& session : m_sessions)
        {
            if (!session->IsJoined() || session->ShouldClose() || session.get() == exclude) continue;
            if (session->GetRoomId() != roomId) continue;
            session->Send(packet);
        }
    }

private:
    SessionList m_sessions;         ///< 接続中の全員（持ち主はこのクラス）
    uint64_t m_lastHeartbeatMs = 0; ///< 最後に生存確認を送った時刻
};