/**
 * @file ServerConnection.h
 * @brief サーバーとの接続（ソケット・入室・生存確認・切断の検知・時計合わせ）
 * @details
 * 届いたTCPパケットの中身は解釈せず、窓口（MultiplayerManager）へ返す。
 * 入室の許可・拒否だけは接続そのものの状態なので、窓口から知らせてもらう
 */
#pragma once
#include "UdpConnection.h"
#include "TcpConnection.h"
#include "NetworkConfig.h"
#include "NetworkPacket.h"
#include "ClockSync.h"

#include <cstdint>
#include <vector>

 /// @brief サーバーとの接続状態
enum class ConnectionState
{
    Offline,  ///< ソロ、または未接続
    Online,   ///< 接続中
    Rejected, ///< 入室を断られた
    Lost,     ///< 通信が途絶えた
};

class ServerConnection
{
public:
    ServerConnection() = default;
    ~ServerConnection();
    ServerConnection(const ServerConnection&) = delete;            // ソケットを二重に閉じないよう、コピーさせない
    ServerConnection& operator=(const ServerConnection&) = delete;

    /// @brief 希望するIDを乱数で決める（衝突したらサーバーが振り直す）
    void GenerateClientId();

    /**
     * @brief サーバーへ接続して入室を要求する
     * @param config 接続先
     * @param carParamsHash 車の性能のハッシュ（Join に入れて送る。中身は知らず、数として運ぶだけ）
     * @return 接続できたら true（入室の可否は後から届く）
     */
    bool Connect(const NetworkConfig& config, uint32_t carParamsHash);

    /// @brief 切断してオフラインに戻す
    void Disconnect();

    /**
     * @brief 届いたTCPパケットを受け取る（何か届けばサーバーは生きているとみなす）
     * @return 届いたパケット（1つずつ、ヘッダーから始まる）
     */
    std::vector<std::vector<char>> ReceiveTcp();

    /**
     * @brief 接続が続いているかを確かめ、必要なら生存確認を送る
     * @details 入室を断られた・TCPが切れた・長く応答がない場合は、ソケットを閉じて false を返す
     * @return まだ接続中なら true
     */
    bool CheckAlive();

    /**
     * @brief 入室が許可された（IDが振り直されていれば従い、UDPに載せるトークンを覚える）
     * @param assignedId サーバーが決めたID
     * @param sessionToken サーバーが決めたトークン（本人だけが知っている）
     */
    void OnJoinAccepted(uint8_t assignedId, uint32_t sessionToken);

    /**
     * @brief 入室を断られた
     * @param reason 断られた理由
     */
    void OnJoinRejected(JoinRejectReason reason);

    /**
     * @brief UDPを受信し、Pingを時計合わせに使う（何か届けばサーバーは生きているとみなす）
     * @param out 受信結果の書き込み先
     */
    void ReceiveUdp(ReceivedPackets& out);

    /**
     * @brief 時計合わせに必要な間隔でPingを送る（入室が許可されてから）
     * @return 送ったら true（帯域の計測に使う）
     */
    bool SendPingIfDue();

    /**
     * @brief UDPで送る（PacketCarUpdate には連番が自動で付く）
     * @param packet 送るパケット
     */
    template <typename T>
    void SendUdp(const T& packet) { m_udp.SendPacket(packet); }

    /// @brief 座標の連番を1つ進める（悪い回線の再現で、送らずに捨てた座標の分。受け手が連番の抜けでロスに気づける）
    void SkipCarSequence() { m_udp.SkipCarSequence(); }

    /**
     * @brief TCPで送る
     * @param packet 送るパケット
     */
    template <typename T>
    void SendTcp(const T& packet) { m_tcp.SendPacket(packet); }

    bool IsOnline() const { return m_state == ConnectionState::Online; } ///< 接続中か
    bool IsJoined() const { return m_isJoined; }                         ///< サーバーへの入室が許可されたか
    ConnectionState GetState() const { return m_state; }                 ///< 接続状態
    JoinRejectReason GetRejectReason() const { return m_rejectReason; }  ///< 入室を断られた理由
    uint8_t GetMyClientId() const { return m_myClientId; }               ///< 自分のID
    const ClockSync& GetClock() const { return m_clockSync; }            ///< サーバーとの時計合わせ

    /// @brief サイズが合わずに捨てたUDPパケットの数（デバッグUIの表示用）
    int GetMalformedPacketCount() const { return m_udp.GetMalformedPacketCount(); }

    /// @brief 不正対策の確認用に、次に送るUDPだけ違うトークンにする（デバッグUIからのみ使用する）
    void CorruptNextUdpTokenForTest() { m_udp.CorruptNextSessionTokenForTest(); }

private:
    static constexpr uint32_t HEARTBEAT_INTERVAL_MS = 1000;  ///< 生存確認の間隔
    static constexpr uint32_t CONNECTION_TIMEOUT_MS = 10000; ///< 無応答で切断とみなす時間

    UdpConnection m_udp;   ///< 座標とPing（届かなくてもいい・速さが大事なもの）
    TcpConnection m_tcp;   ///< 入室・準備・GOの時刻・着順（確実に届けたいもの）
    ClockSync m_clockSync; ///< サーバーとの時計合わせ

    ConnectionState m_state = ConnectionState::Offline;
    JoinRejectReason m_rejectReason = JoinRejectReason::RoomFull;
    uint8_t m_myClientId = 0;
    bool m_isJoined = false;             ///< 入室が許可されたか（それまではサーバーに認証されていない）
    uint32_t m_lastServerResponseMs = 0; ///< サーバーから最後に何か届いた時刻
    uint32_t m_lastHeartbeatSentMs = 0;
    uint32_t m_lastPingSentMs = 0;

    void CloseSockets(); ///< ソケットを閉じる
};