/**
 * @file UdpRelay.h
 * @brief UDP の受け口（本人確認・Ping への返事・車の状態を検証してから中継）
 * @details
 * UDP は送り元を偽れるので、入室時に TCP で渡したトークンと IP の両方を確かめてから扱う。
 * 車の状態はクライアントが計算したもの（クライアント権威）なので、ありえない動きをサーバー側で検証してから他の人へ配る
 */
#pragma once
#include "Connection/SocketPlatform.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>
#include "Validation/CarMotionVerifier.h"
#include "Connection/ClientSessions.h"
#include "Validation/ClockRateMonitor.h"
#include "Validation/GameStateValidator.h"
#include "Validation/ProgressTrail.h"
#include "Connection/ReliableLinks.h"
#include "Room/RoomDirectory.h"
#include "Connection/ServerSockets.h"

class UdpRelay
{
public:
    /**
     * @param sockets UDP を読み書きするソケット（持ち主は GameServer）
     * @param sessions 接続中の人の一覧（トークンと IP を確かめるのに使う。持ち主は GameServer）
     * @param rooms 部屋の案内（届いた進行度を、送った人のいる部屋に渡す。持ち主は GameServer）
     * @param trail 中継した座標の履歴（アイテムの請求を確かめるのに使う。持ち主は GameServer）
     * @param reliable 各クライアントとの RUDP（届いた知らせの番号と確認・送り直し。持ち主は GameServer）
     * @param motion 車の動きの計算し直し（検証を通った状態を渡す。集計は各部屋が出す。持ち主は GameServer）
     */
    UdpRelay(ServerSockets& sockets, ClientSessions& sessions, RoomDirectory& rooms, ProgressTrail& trail, ReliableLinks& reliable,
        CarMotionVerifier& motion)
        : m_sockets(sockets), m_sessions(sessions), m_rooms(rooms), m_trail(trail), m_reliable(reliable), m_motion(motion) {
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
     * @brief RUDP の送るもの（初めて・送り直し・確認だけ）を、送り先が分かっている人へ送る（毎ティック呼ぶ）
     * @param nowMs 今の時刻
     */
    void FlushReliable(uint64_t nowMs);

    /**
     * @brief 各クライアントの時計の進む速さを、一定の間隔でログに出す（ずれが大きければ警告）
     * @param nowMs 今の時刻
     */
    void LogClockRates(uint64_t nowMs);

private:
    static constexpr int MAX_DATAGRAMS_PER_TICK = 256;         ///< 1回で読む UDP の上限
    static constexpr uint64_t WARNING_LOG_INTERVAL_MS = 1000;  ///< 同じ警告を出す最短の間隔
    static constexpr uint64_t CLOCK_LOG_INTERVAL_MS = 10000;   ///< 時計の進む速さをログに出す間隔
    static constexpr uint64_t RESIM_LOG_INTERVAL_MS = 100;     ///< 大きなずれを1件ずつ出す最短の間隔（正直な走りでは1レースに数件なので、原因を全部見られるよう短く）

    /// @brief 同じログを一定の間隔より短く出さない（同じ警告でログが溢れないように）
    class LogThrottle
    {
    public:
        explicit LogThrottle(uint64_t intervalMs) : m_intervalMs(intervalMs) {}

        /// @brief 今出してよいか（よければ、出した時刻として覚える）
        bool ShouldLog(uint64_t nowMs);

    private:
        uint64_t m_intervalMs;
        uint64_t m_lastLogMs = 0;
    };

    ServerSockets& m_sockets;
    ClientSessions& m_sessions;
    RoomDirectory& m_rooms;
    ProgressTrail& m_trail;
    ReliableLinks& m_reliable;
    CarMotionVerifier& m_motion;
    std::vector<ReliableLinks::Outgoing> m_reliableOut; ///< 送る RUDP のデータグラム（毎回使い回す）

    std::array<sockaddr_in, MAX_PLAYERS> m_endpoints{};   ///< UDP の送り先（ID が添字）
    std::array<bool, MAX_PLAYERS> m_isEndpointActive{};   ///< 送り先が分かっているか

    /// @brief 1人分の、届いた車の状態がどこまで進んだか（直近の集計。履歴に残らないとアイテムの請求が確かめられない）
    struct CarFlow
    {
        int received = 0;          ///< 届いた数
        int movementRejected = 0;  ///< ありえない動きとして弾いた数
        int notRelayed = 0;        ///< 計算し直しのずれで疑っていて、中継しなかった数
        int recorded = 0;          ///< 履歴に残した数
        int tooOld = 0;            ///< 状態の時刻が古すぎて残さなかった数
        int tooFuture = 0;         ///< 状態の時刻が未来すぎて残さなかった数
        int outOfOrder = 0;        ///< 順番が入れ替わって届いて残さなかった数
        int32_t lastAgeMs = 0;     ///< 最後に届いた状態の古さ（受け取った時刻 − 状態の時刻。負なら未来）
    };
    std::vector<CarFlow> m_carFlows = std::vector<CarFlow>(MAX_PLAYERS); ///< ID が添字
    LogThrottle m_carFlowLog{ WARNING_LOG_INTERVAL_MS };                  ///< 履歴に残らなかった人の集計

    /// @brief 届いた状態が履歴に残らなかった人がいれば、その内訳をログに出して集計を始め直す（1秒に1回まで）
    void LogCarFlows(uint64_t nowMs);

    GameStateValidator m_stateValidator; ///< 車の状態がありえる動きか（トークンバケット）
    ClockRateMonitor m_clockMonitor;     ///< 時計の進む速さ（スピードハックを見つける）

    LogThrottle m_spoofLog{ WARNING_LOG_INTERVAL_MS }; ///< なりすましの警告
    LogThrottle m_cheatLog{ WARNING_LOG_INTERVAL_MS }; ///< ありえない動きの警告
    LogThrottle m_clockLog{ CLOCK_LOG_INTERVAL_MS };   ///< 時計の進む速さ
    LogThrottle m_resimLog{ RESIM_LOG_INTERVAL_MS };   ///< 計算し直した動きとの大きなずれ（原因を調べるため）

    /**
     * @brief 検証を通った車の状態を、同じ物理で計算し直してずれを記録する
     * @return 中継してよければ true（大きなずれが続いて疑っている間は false）
     */
    bool ObserveMotion(const MatchRoom& room, const PacketCarUpdate& update, uint64_t nowMs);

    /// @brief UDP を1件処理する（大きさ → 本人確認 → 種類ごとの処理）
    void HandleDatagram(const char* data, size_t size, const sockaddr_in& from, uint64_t nowMs);

    /**
     * @brief 名乗った ID の本人かを、トークンと IP で確かめる
     * @return 本人ならその人のセッション。違えば nullptr（警告のログも出す）
     */
    TcpSession* Authenticate(const PacketHeader& header, const char* data, const sockaddr_in& from, uint64_t nowMs);

    /// @brief Ping に受け取った時刻を書いて返す（時計の進む速さも測る）
    void ReplyPing(const char* data, size_t size, const sockaddr_in& from, uint64_t nowMs);

    /// @brief RUDP のデータグラムの番号と確認を処理し、初めて届いた知らせを部屋の担当へ渡す（TCP で届いた時と同じ入口）
    void HandleReliable(TcpSession& sender, const char* data, size_t size, uint64_t nowMs);

    /// @brief 車の状態を検証し、進行度を記録してから（履歴にも残す）、同じ部屋の送った本人以外へ中継する
    void RelayCarUpdate(const TcpSession& sender, const char* data, size_t size, uint64_t nowMs);

    /// @brief 同じ部屋の、指定した ID 以外の全員へ UDP で送る（ほかの部屋の人には届かない）
    void SendToRoomExcept(uint8_t roomId, const void* data, int size, uint8_t excludeId);

    /// @brief UDP で受け付ける種類の正しい大きさ（受け付けない種類は 0）
    static size_t GetExpectedSize(PacketType type);
};