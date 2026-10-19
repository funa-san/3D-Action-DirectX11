/**
 * @file UdpRelay.h
 * @brief UDP の受け口（本人確認・Ping への返事・車の状態を検証してから中継）
 * @details
 * UDP は送り元を偽れるので、入室時に TCP で渡したトークンと IP の両方を確かめてから扱う。
 * 車の状態はクライアントが計算したもの（クライアント権威）なので、ありえない動きをサーバー側で検証してから他の人へ配る。
 * 送った本人には、サーバーが見ているその車（最後に受け付けた状態と、弾いたかどうか）を返す（ServerViewEcho）
 */
#pragma once
#include <winsock2.h>
#include <array>
#include <cstddef>
#include <cstdint>
#include "ClientSessions.h"
#include "ClockRateMonitor.h"
#include "GameStateValidator.h"
#include "MatchRoom.h"
#include "ProgressTrail.h"
#include "ServerSockets.h"
#include "ServerViewEcho.h"

class UdpRelay
{
public:
    /**
     * @param sockets UDP を読み書きするソケット（持ち主は GameServer）
     * @param sessions 接続中の人の一覧（トークンと IP を確かめるのに使う。持ち主は GameServer）
     * @param room 部屋と試合の状態（届いた進行度を渡す。持ち主は GameServer）
     * @param trail 中継した座標の履歴（アイテムの請求を確かめるのに使う。持ち主は GameServer）
     */
    UdpRelay(ServerSockets& sockets, ClientSessions& sessions, MatchRoom& room, ProgressTrail& trail)
        : m_sockets(sockets), m_sessions(sessions), m_room(room), m_trail(trail) {
    }

    /**
     * @brief 届いている UDP を読み切り、1件ずつ処理する
     * @param nowMs 今の時刻
     */
    void ReceiveAll(uint64_t nowMs);

    /**
     * @brief 切断した人の送り先と記録を消す
     * @param id 切断した人の ID
     */
    void ForgetClient(uint8_t id);

    /**
     * @brief 各クライアントの時計の進む速さを、一定の間隔でログに出す（ずれが大きければ警告）
     * @param nowMs 今の時刻
     */
    void LogClockRates(uint64_t nowMs);

private:
    static constexpr int MAX_DATAGRAMS_PER_TICK = 256;         ///< 1回で読む UDP の上限
    static constexpr uint64_t WARNING_LOG_INTERVAL_MS = 1000;  ///< 同じ警告を出す最短の間隔
    static constexpr uint64_t CLOCK_LOG_INTERVAL_MS = 10000;   ///< 時計の進む速さをログに出す間隔

    /// @brief 同じログを一定の間隔より短く出さない（同じ警告でログが溢れないように）
    class LogThrottle
    {
    public:
        explicit LogThrottle(uint64_t intervalMs) : m_intervalMs(intervalMs) {}

        /// @brief 今出してよいか（よければ、出した時刻として覚える）
        bool ShouldLog(uint64_t nowMs)
        {
            if (nowMs - m_lastLogMs < m_intervalMs) return false;
            m_lastLogMs = nowMs;
            return true;
        }

    private:
        uint64_t m_intervalMs;
        uint64_t m_lastLogMs = 0;
    };

    ServerSockets& m_sockets;
    ClientSessions& m_sessions;
    MatchRoom& m_room;
    ProgressTrail& m_trail;

    std::array<sockaddr_in, MAX_PLAYERS> m_endpoints{};   ///< UDP の送り先（ID が添字）
    std::array<bool, MAX_PLAYERS> m_isEndpointActive{};   ///< 送り先が分かっているか

    GameStateValidator m_stateValidator; ///< 車の状態がありえる動きか（トークンバケット）
    ClockRateMonitor m_clockMonitor;     ///< 時計の進む速さ（スピードハックを見つける）
    ServerViewEcho m_viewEcho;           ///< サーバーが見ている車を、送った本人に返す

    LogThrottle m_spoofLog{ WARNING_LOG_INTERVAL_MS }; ///< なりすましの警告
    LogThrottle m_cheatLog{ WARNING_LOG_INTERVAL_MS }; ///< ありえない動きの警告
    LogThrottle m_clockLog{ CLOCK_LOG_INTERVAL_MS };   ///< 時計の進む速さ

    /// @brief UDP を1件処理する（大きさ → 本人確認 → 種類ごとの処理）
    void HandleDatagram(const char* data, size_t size, const sockaddr_in& from, uint64_t nowMs);

    /**
     * @brief 名乗った ID の本人かを、トークンと IP で確かめる
     * @return 本人ならその人のセッション。違えば nullptr（警告のログも出す）
     */
    TcpSession* Authenticate(const PacketHeader& header, const char* data, const sockaddr_in& from, uint64_t nowMs);

    /// @brief Ping に受け取った時刻を書いて返す（時計の進む速さも測る）
    void ReplyPing(const char* data, size_t size, const sockaddr_in& from, uint64_t nowMs);

    /// @brief 車の状態を検証し、進行度を記録してから（履歴にも残す）、送った本人以外へ中継する。本人にはサーバーが見ている車を返す
    void RelayCarUpdate(uint8_t senderId, const char* data, size_t size, uint64_t nowMs);

    /// @brief サーバーが見ている車を、送った本人へ返す（返す時だけ）
    void SendViewEcho(uint8_t senderId, const PacketCarUpdate& update, bool isAccepted, uint64_t nowMs);

    /// @brief 指定した ID 以外の全員へ UDP で送る
    void SendToAllExcept(const void* data, int size, uint8_t excludeId);

    /// @brief UDP で受け付ける種類の正しい大きさ（受け付けない種類は 0）
    static size_t GetExpectedSize(PacketType type);
};