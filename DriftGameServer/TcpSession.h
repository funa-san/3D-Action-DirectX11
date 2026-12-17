/**
 * @file TcpSession.h
 * @brief クライアント1人分のTCP接続（送受信バッファと生存確認）を管理するクラス
 * @details
 * 非ブロッキングの send は一度に全部送れるとは限らないため、送信キューを持ちます。
 * キューなしで送ると、回線が詰まった時にパケットの途中が欠け、
 * それ以降のストリームがすべて読めなくなります。
 */
#pragma once
#include "SocketPlatform.h"
#include <cstdint>
#include <vector>
#include <stdexcept>
#include <type_traits>
#include "Packet.h"

class TcpSession
{
public:
    TcpSession(SOCKET sock, uint32_t peerIpV4, uint64_t nowMs);
    ~TcpSession();

    // ソケットを所有しているためコピー禁止
    TcpSession(const TcpSession&) = delete;
    TcpSession& operator=(const TcpSession&) = delete;

    SOCKET GetSocket() const { return m_socket; }
    uint32_t GetPeerIpV4() const { return m_peerIpV4; }

    // --- 入室状態 ---
    /**
     * @brief サーバーに入室させる（部屋にはまだ入っていない）
     * @param id 決まったID
     * @param sessionToken UDPで本人だと確かめるためのトークン（本人にだけTCPで渡す）
     * @param carParamsHash 車の性能のハッシュ（部屋に入る時に、部屋の基準と比べる）
     */
    void Join(uint8_t id, uint32_t sessionToken, uint32_t carParamsHash)
    {
        m_id = id; m_sessionToken = sessionToken; m_carParamsHash = carParamsHash; m_isJoined = true;
    }
    uint8_t GetId() const { return m_id; }
    uint32_t GetSessionToken() const { return m_sessionToken; }
    uint32_t GetCarParamsHash() const { return m_carParamsHash; }
    bool IsJoined() const { return m_isJoined; }

    // --- 部屋 ---
    uint8_t GetRoomId() const { return m_roomId; }                 ///< いる部屋（NO_ROOM なら一覧を見ている）
    bool IsInRoom() const { return m_roomId != NO_ROOM; }          ///< どこかの部屋にいるか
    void SetRoomId(uint8_t roomId) { m_roomId = roomId; }          ///< 入った部屋（出たら NO_ROOM）

    // --- 生存確認 ---
    void Touch(uint64_t nowMs) { m_lastRecvMs = nowMs; }
    uint64_t GetLastRecvMs() const { return m_lastRecvMs; }
    uint64_t GetConnectedMs() const { return m_connectedMs; }

    // --- 切断予約（走査中に消すと危険なので、印を付けて後でまとめて消す） ---
    void MarkForClose() { m_shouldClose = true; }
    bool ShouldClose() const { return m_shouldClose; }

    // --- 受信 ---
    /**
     * @brief OS に届いている分を読み切り、受信バッファに足す
     * @param nowMs 受け取った時刻（生存確認に使う）
     * @throws std::runtime_error 相手が切断した・読み込みに失敗した・受信バッファがあふれた
     */
    void ReceiveAvailable(uint64_t nowMs);

    void AppendData(const char* data, int size);
    std::vector<std::vector<char>> ExtractPackets();

    // --- 送信 ---
    template <typename T>
    void Send(const T& packet)
    {
        static_assert(std::is_trivially_copyable_v<T>, "Only trivially copyable types can be sent.");
        QueueSend(reinterpret_cast<const char*>(&packet), sizeof(T));
    }

    /// @brief 組み立て済みのバイト列を送る（サーバーのログのように、長さが決まっていないパケット用）
    void SendBytes(const std::vector<char>& bytes) { QueueSend(bytes.data(), bytes.size()); }

    // --- サーバーのログ ---
    bool HasReceivedLogHistory() const { return m_hasReceivedLogHistory; } ///< それまでのログをもう送ったか
    void MarkLogHistorySent() { m_hasReceivedLogHistory = true; }          ///< それまでのログを送った

    /**
     * @brief 送信キューをOSへ渡せるだけ渡す（残りは書き込み可能になってから送る）
     */
    void FlushSend();
    bool HasPendingSend() const { return !m_sendBuffer.empty(); }

private:
    // メモリ枯渇攻撃を防ぐための上限
    static constexpr size_t MAX_RECV_BUFFER_SIZE = 64 * 1024;

    // ここまで溜まるのは、相手が受信していない（回線が死んでいる）状態
    static constexpr size_t MAX_SEND_BUFFER_SIZE = 64 * 1024;

    SOCKET m_socket;
    uint32_t m_peerIpV4;                        ///< accept時の接続元IP（UDPのなりすまし検証用）
    uint8_t m_id = 0;
    uint32_t m_sessionToken = NO_SESSION_TOKEN; ///< UDPで本人だと確かめるためのトークン
    uint32_t m_carParamsHash = 0;               ///< 入室の時に届いた車の性能のハッシュ
    uint8_t m_roomId = NO_ROOM;                 ///< いる部屋
    bool m_isJoined = false;
    bool m_shouldClose = false;
    bool m_hasReceivedLogHistory = false;       ///< 入室した後、それまでのサーバーのログを送ったか

    uint64_t m_connectedMs;
    uint64_t m_lastRecvMs;

    std::vector<char> m_recvBuffer;
    std::vector<char> m_sendBuffer;

    void QueueSend(const char* data, size_t size);
};