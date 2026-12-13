/**
 * @file ServerConnection.h
 * @brief サーバーとの接続（ソケット・入室・生存確認・切断の検知・時計合わせ）
 * @details
 * 届いたTCPパケットの中身は解釈せず、窓口（MultiplayerManager）へ返す。
 * 入室の許可・拒否だけは接続そのものの状態なので、窓口から知らせてもらう
 */
#pragma once
#include "Network/Transport/UdpConnection.h"
#include "Network/Transport/TcpConnection.h"
#include "Network/Session/NetworkConfig.h"
#include "NetworkPacket.h"
#include "Network/Session/ClockSync.h"
#include "ReliableChannel.h"

#include <cstdint>
#include <functional>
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
     * @param courseHash 道の形のハッシュ（CourseRoad::HashPoints。これも数として運ぶだけ）
     * @return 接続できたら true（入室の可否は後から届く）
     */
    bool Connect(const NetworkConfig& config, uint32_t carParamsHash, uint32_t courseHash);

    /// @brief 切断してオフラインに戻す
    void Disconnect();

    /**
     * @brief 届いたTCPパケットを受け取る（何か届けばサーバーは生きているとみなす）
     * @details RUDP で届いてまだ取り出されていない知らせも、後ろに付けて返す（中身は同じ形なので、同じ処理で扱える）
     * @return 届いたパケット（1つずつ、ヘッダーから始まる）
     */
    std::vector<std::vector<char>> ReceiveTcp();

    /**
     * @brief RUDP で届いた知らせを取り出す（ReceiveUdp の後に呼ぶと、そのフレームのうちに扱える）
     * @return 届いた知らせ（1つずつ、ヘッダーから始まる。TCP で届いたものと同じ形）
     */
    std::vector<std::vector<char>> TakeReliableMessages();

    /**
     * @brief RUDP で送る（確認が来るまで、ReceiveUdp のたびに送り直す）
     * @param packet 送る知らせ（MAX_RELIABLE_PAYLOAD まで）
     */
    template <typename T>
    void SendReliable(const T& packet)
    {
        static_assert(sizeof(T) <= MAX_RELIABLE_PAYLOAD, "Too large for RUDP. Send it over TCP.");
        m_reliable.Queue(&packet, sizeof(T));
        FlushReliable(); // 待たせずに、すぐ1回目を送る
    }

    /**
     * @brief アイテムの知らせを、サーバーが決めた方法（RUDP か TCP）で送る
     * @param packet 送る知らせ
     */
    template <typename T>
    void SendItemMessage(const T& packet)
    {
        if (m_itemTransport == ItemTransport::Rudp) SendReliable(packet);
        else SendTcp(packet);
    }

    /**
     * @brief RUDP のデータグラムを、悪い回線の再現で落とすかを決める関数を渡す（行きも帰りも、1つごとに聞く）
     * @param shouldDrop 落とすなら true を返す関数（空なら落とさない）
     */
    void SetReliableLossSimulation(std::function<bool()> shouldDrop) { m_shouldDropReliable = std::move(shouldDrop); }

    const ReliableChannel& GetReliableChannel() const { return m_reliable; } ///< RUDP の記録（通信モニターに出す）
    ItemTransport GetItemTransport() const { return m_itemTransport; }       ///< アイテムの知らせの送り方

    /**
     * @brief 接続が続いているかを確かめ、必要なら生存確認を送る
     * @details 入室を断られた・TCPが切れた・長く応答がない場合は、ソケットを閉じて false を返す
     * @return まだ接続中なら true
     */
    bool CheckAlive();

    /**
     * @brief 入室が許可された（IDが振り直されていれば従い、UDPに載せるトークンとアイテムの知らせの送り方を覚える）
     * @param accepted 届いた入室許可
     */
    void OnJoinAccepted(const PacketJoinAccepted& accepted);

    /**
     * @brief 入室を断られた
     * @param reason 断られた理由
     */
    void OnJoinRejected(JoinRejectReason reason);

    /**
     * @brief UDPを受信し、Pingを時計合わせに使う（何か届けばサーバーは生きているとみなす）
     * @details RUDP のデータグラムもここで処理し（確認を読み・新しい知らせを預かる）、送り直しと確認の返事を送る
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

    ReliableChannel m_reliable;                         ///< RUDP（サーバーとの間の、落とせない知らせ）
    std::vector<std::vector<char>> m_reliableInbox;     ///< RUDP で届き、まだ取り出されていない知らせ
    std::vector<ReliableChannel::Outgoing> m_reliableOut; ///< 送るデータグラム（毎回使い回す）
    std::function<bool()> m_shouldDropReliable;         ///< 悪い回線の再現（空なら落とさない）
    ItemTransport m_itemTransport = ItemTransport::Rudp; ///< アイテムの知らせの送り方（入室許可で決まる）

    void CloseSockets(); ///< ソケットを閉じる

    /// @brief 届いた RUDP のデータグラムを処理する（新しい知らせだけ m_reliableInbox へ）
    void HandleReliableDatagram(const std::vector<char>& datagram, uint32_t nowMs);

    /// @brief 送る時になった RUDP のデータグラムを送る（初めて・送り直し・確認だけ）
    void FlushReliable();
};