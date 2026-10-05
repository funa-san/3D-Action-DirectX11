/**
 * @file GameServer.h
 * @brief TCP（進行管理）とUDP（リアルタイム中継）を扱う専用サーバー
 * @details 入室・開始・GOの時刻・着順・切断はサーバーが決め、車の座標は検証してから中継する
 */
#pragma once
#include <winsock2.h>
#include <array>
#include <memory>
#include <vector>
#include "TcpSession.h"
#include "MatchRoom.h"
#include "ClientIdAllocator.h"
#include "GameStateValidator.h"
#include "ClockRateMonitor.h"

class GameServer
{
public:
    GameServer() = default;
    ~GameServer() { Cleanup(); }

    GameServer(const GameServer&) = delete;
    GameServer& operator=(const GameServer&) = delete;

    /**
     * @brief ソケットを準備する
     * @param port 待ち受けポート（TCP/UDP共通）
     * @return 成功したら true
     */
    bool Init(uint16_t port);

    /// @brief メインループを回す（終了するまで戻らない）
    void Run();

private:
    static constexpr long TICK_INTERVAL_MS = 50;             ///< 定期処理の間隔
    static constexpr uint64_t HEARTBEAT_INTERVAL_MS = 1000;  ///< 生存確認を送る間隔
    static constexpr uint64_t CONNECTION_TIMEOUT_MS = 10000; ///< 無通信で切断とみなす時間
    static constexpr uint64_t JOIN_TIMEOUT_MS = 5000;        ///< Joinを待つ上限
    static constexpr size_t MAX_CONNECTIONS = 16;            ///< 同時接続数の上限（select の監視上限対策）
    static constexpr int MAX_DATAGRAMS_PER_TICK = 256;       ///< 1回で読むUDPの上限
    static constexpr uint64_t CLOCK_LOG_INTERVAL_MS = 10000; ///< 時計の進む速さをログに出す間隔

    uint16_t m_port = 0;
    bool m_isWinsockStarted = false;
    SOCKET m_tcpListenSocket = INVALID_SOCKET;
    SOCKET m_udpSocket = INVALID_SOCKET;

    std::vector<std::unique_ptr<TcpSession>> m_tcpClients; ///< 接続中のセッション
    MatchRoom m_room;                                      ///< 部屋の状態

    std::array<sockaddr_in, MAX_PLAYERS> m_udpClients{};   ///< UDPの送信先（IDが添字）
    std::array<bool, MAX_PLAYERS> m_udpClientActive{};     ///< UDPの送信先が有効か

    ClientIdAllocator m_idAllocator;
    GameStateValidator m_stateValidator;
    ClockRateMonitor m_clockMonitor; ///< 時計の進む速さ（スピードハックを見つける）

    uint64_t m_lastHeartbeatMs = 0;
    uint64_t m_lastSpoofLogMs = 0;
    uint64_t m_lastCheatLogMs = 0;
    uint64_t m_lastClockLogMs = 0;

    bool SetupSockets(uint16_t port); ///< UDP/TCPソケットを作る
    void Cleanup();                   ///< すべてのソケットを閉じる

    // ---- 接続・受信 ----
    void HandleNewConnection(uint64_t nowMs);                                                 ///< 新しいTCP接続を受け付ける
    void HandleTcpData(TcpSession& session, uint64_t nowMs);                                  ///< TCPを読み切ってパケットを処理する
    void HandleUdpData(uint64_t nowMs);                                                       ///< UDPを読み切る
    void HandleDatagram(const char* data, int size, const sockaddr_in& from, uint64_t nowMs); ///< UDPを1件処理する

    // ---- TCPパケット ----
    void ProcessTcpPacket(TcpSession& session, const std::vector<char>& packet, uint64_t nowMs);   ///< 種類ごとに振り分ける
    void HandleJoinPacket(TcpSession& session, const std::vector<char>& packet);                   ///< 入室要求
    void HandleReadyPacket(TcpSession& session, const std::vector<char>& packet, uint64_t nowMs);  ///< 準備状態・開始要求
    void HandleFinishReport(TcpSession& session, const std::vector<char>& packet, uint64_t nowMs); ///< ゴールタイムの報告
    void RejectJoin(TcpSession& session, JoinRejectReason reason);                                 ///< 入室を断って切断する

    // ---- 定期処理・切断 ----
    void UpdateConnections(uint64_t nowMs);             ///< 生存確認の送信とタイムアウト判定
    void UpdateRaceStart(uint64_t nowMs);               ///< 条件がそろったらGOの時刻を配る
    void UpdateRaceResult(uint64_t nowMs);              ///< 条件がそろったら着順を配る
    void RemoveClosedSessions();                        ///< 切断予約されたセッションを消す
    void OnSessionClosed(const TcpSession& session);    ///< 切断した人を部屋から外して通知する
    void LogIfReturnedToLobby(MatchPhase before) const; ///< ロビーに戻ったらログを出す
    void LogClockRates(uint64_t nowMs);                 ///< 各クライアントの時計の進む速さをログに出す（ずれが大きければ警告）

    /// @brief IDから入室済みのセッションを探す
    TcpSession* FindSessionById(uint8_t id);

    /**
     * @brief 入室済みの全員へTCPで送る
     * @param exclude 送らない相手（nullptr なら全員）
     */
    template <typename T>
    void BroadcastTcp(const T& packet, const TcpSession* exclude = nullptr)
    {
        for (auto& session : m_tcpClients)
        {
            if (!session->IsJoined() || session->ShouldClose() || session.get() == exclude) continue;
            session->Send(packet);
        }
    }

    /// @brief 指定したID以外の全員へUDPで送る
    void BroadcastUdp(const char* data, int size, uint8_t excludeId);
};