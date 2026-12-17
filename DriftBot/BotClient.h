/**
 * @file BotClient.h
 * @brief 画面を持たないクライアント1人分（入室 → 準備 → 読み込み → GO → 走る → ゴール → ロビーへ戻る を繰り返す）
 * @details
 * 通信は本物のクライアントと同じ ServerConnection を使う（ソケット・入室・生存確認・時計合わせ・トークン）。
 * bot 用に通信を書き直すと「bot では動くがゲームでは壊れている」を見逃すので、作るのは試合の流れと計測だけにする。
 * スレッドは使わない。main のループから Update を呼ぶだけなので、何人いても処理の順番が決まっていて追いやすい
 */
#pragma once
#include "Course/BotCourse.h"
#include "BotOptions.h"
#include "Measurement/LatencySamples.h"
#include "Network/Diagnostics/SimulatedLink.h"
#include "Network/Session/ServerConnection.h"

#include <cstdint>
#include <random>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

/// @brief bot 1人分の計測結果
struct BotReport
{
    int racesCompleted = 0;   ///< 結果まで届いたレースの数
    int racesFinished = 0;    ///< そのうち、完走（DNF でない）と認められた数
    std::vector<PacketRaceResult> results; ///< 届いた結果（bot どうしで食い違っていないかを比べる）

    LatencySamples rttMs;     ///< Ping の往復時間
    LatencySamples stateAgeMs; ///< 他の bot の座標が、計算されてから届くまでの時間（送る側の遅れ + サーバーの中継 + 受け取り）
    LatencySamples jitterMs;   ///< 届いた間隔と送った間隔の差（RFC 3550 のジッターと同じ考え方。ループの刻み 5ms より小さい差は見分けられない）
    LatencySamples lossBurstLength; ///< 連番の穴1つごとの、続けて届かなかった座標の数（1つずつ落ちるのか、まとめて落ちるのかを見る）

    /// @brief 時刻つきの計測値1つ（時間の流れでグラフにするために CSV へ書く）
    struct Sample
    {
        uint32_t localMs; ///< 記録した時刻（NetworkClock）
        char kind;        ///< 'r' RTT, 'a' 届くまでの時間, 'j' ジッター, 'l' 続けて落ちた数
        int32_t value;    ///< 値（'l' は個数、それ以外は ms）
    };
    std::vector<Sample> samples;

    uint64_t carUpdatesSent = 0;      ///< 送った座標（回線の再現で捨てたものは含まない）
    uint64_t carUpdatesDropped = 0;   ///< 回線の再現で捨てた座標
    uint64_t carUpdatesReceived = 0;  ///< 届いた他の bot の座標
    uint64_t carUpdatesMissing = 0;   ///< 連番が飛んでいて、届かなかったと分かる座標（送った後に消えた分。回線の再現で捨てた分は入らない）
    uint64_t carUpdatesReordered = 0; ///< 前より古い連番で届いた座標
    std::set<uint8_t> carUpdateSenders; ///< 座標が届いた送り主の ID（同じ部屋の人だけのはず。部屋が分かれているかを確かめる）

    int itemClaims = 0;   ///< アイテムの箱を請求した数
    int itemWins = 0;     ///< 自分が取ったと決まった数
    int itemRejected = 0; ///< 受け付けられなかった数（その時刻の位置が確かめられなかった・遠かった）
    LatencySamples itemResultMs; ///< 箱を請求してから、その箱の結果が届くまで（RUDP と TCP を比べる数字。サーバーの取り合いの窓 100ms も入る）
    int itemUnanswered = 0;      ///< 請求したのに、次のレースが始まるまで結果が届かなかった数

    std::string failure;  ///< 失敗した理由（空なら失敗していない）
};

class BotClient
{
public:
    /**
     * @param index bot の番号（0 から。走る位置と乱数の種に使う）
     * @param options 起動オプション
     */
    BotClient(int index, const BotOptions& options);

    /**
     * @brief サーバーへ接続して入室を要求する
     * @return 接続できたら true
     */
    bool Start();

    /**
     * @brief 毎回のループで呼ぶ（受信・試合の流れ・送信）
     * @param nowMs 今の時刻（NetworkClock）
     */
    void Update(uint32_t nowMs);

    /// @brief 中断する（Ctrl+C やタイムアウトの時）
    void Abort(const std::string& reason);

    bool IsFinished() const { return m_phase == Phase::Done || m_phase == Phase::Failed; } ///< もう動かないか
    bool HasFailed() const { return m_phase == Phase::Failed; }                             ///< 失敗したか
    uint8_t GetClientId() const { return m_connection.GetMyClientId(); }                   ///< サーバーが決めた ID
    uint8_t GetRoomId() const { return m_roomId; }                                         ///< 入った部屋（まだなら NO_ROOM）
    const BotReport& GetReport() const { return m_report; }                                ///< 計測結果
    ItemTransport GetItemTransport() const { return m_connection.GetItemTransport(); }     ///< アイテムの知らせの送り方（サーバーが決めた）
    const ReliableChannelStats& GetReliableStats() const { return m_connection.GetReliableChannel().GetStats(); } ///< RUDP の記録

private:
    /// @brief 試合の流れのどこにいるか
    enum class Phase
    {
        Joining,   ///< 入室と、部屋に入れたかの返事を待っている
        Lobby,     ///< ロビーで準備・開始を待っている
        Loading,   ///< レース画面を読み込んでいる（ふりをしている）
        Countdown, ///< GO を待っている
        Racing,    ///< 走っている
        Finished,  ///< ゴールして、結果を待っている
        Result,    ///< 結果を見ている（少し待ってからロビーへ戻る）
        Done,      ///< 決められた数のレースを終えた
        Failed,    ///< 失敗した
    };

    /// @brief 部屋にいる人（入室順。先頭がホスト）
    struct Member
    {
        uint8_t id = 0;
        bool isReady = false;
    };

    static constexpr uint32_t START_RETRY_MS = 2000;  ///< ホストが開始を頼み直すまでの時間
    static constexpr uint32_t RESULT_VIEW_MS = 2000;  ///< 結果を見てからロビーへ戻るまで

    const int m_index;
    const BotOptions m_options;
    ServerConnection m_connection; ///< 本物のクライアントと同じ通信
    ReceivedPackets m_received;    ///< 毎回使い回す UDP の受信結果
    SimulatedLink<PacketCarUpdate> m_link;
    BotCourse m_course;
    std::mt19937 m_random;
    BotReport m_report;

    Phase m_phase = Phase::Joining;
    uint8_t m_roomId = NO_ROOM;       ///< 入った部屋（サーバーが RoomEntered で知らせた番号）
    std::vector<Member> m_members;
    bool m_hasSentReady = false;
    uint32_t m_lastStartRequestMs = 0;
    bool m_hasRequestedStart = false;

    uint32_t m_loadCompleteAtMs = 0; ///< 読み込みが終わったことにする時刻
    bool m_hasSentLoadComplete = false;
    uint32_t m_goLocalMs = 0;        ///< GO のローカル時刻
    bool m_hasGoTime = false;
    float m_raceSpeed = 0.0f;        ///< このレースの速さ（bot ごと・レースごとに少し変える）
    float m_progress = 0.0f;         ///< スタートからの進行度（周回数単位）
    uint32_t m_lastUpdateMs = 0;     ///< 前回 Update した時刻
    uint32_t m_lastSendMs = 0;       ///< 前回 座標を送った時刻
    uint32_t m_resultAtMs = 0;       ///< 結果が届いた時刻

    std::unordered_map<uint8_t, uint32_t> m_lastSequence; ///< 送り主ごとの、最後に届いた連番

    /// @brief 送り主ごとの、前に届いた座標の届いた時刻（自分の時計）と送った時刻（サーバー時計）
    struct ArrivalMark
    {
        uint32_t arrivalMs = 0;
        uint32_t sendMs = 0;
    };
    std::unordered_map<uint8_t, ArrivalMark> m_lastArrival;
    std::unordered_map<uint8_t, uint32_t> m_claimSentMs;  ///< 結果を待っている請求（箱の番号 → 送った時刻）
    std::unordered_map<uint8_t, uint32_t> m_boxRespawnServerMs; ///< 取られたと分かっている箱が戻る時刻（サーバー時計。本物の画面ではその間 箱が消えているので、請求しない）

    // ---- 受信 ----
    void ReceiveTcp(uint32_t nowMs);
    void HandleTcpPacket(const std::vector<char>& packet, uint32_t nowMs);
    void ReceiveUdp(uint32_t nowMs);

    // ---- 試合の流れ ----
    void UpdateLobby(uint32_t nowMs);
    void UpdateLoading(uint32_t nowMs);
    void UpdateRace(uint32_t nowMs);
    void UpdateResult(uint32_t nowMs);
    void BeginRace(uint32_t nowMs);
    void OnRaceResult(const PacketRaceResult& result, uint32_t nowMs);

    // ---- 送信 ----
    void SendReady();
    void SendCarUpdate(uint32_t nowMs);
    void ClaimItemsPassed(float previousProgress, uint32_t nowMs);

    // ---- 部屋の人 ----
    Member* FindMember(uint8_t id);
    bool IsHost() const;
    bool IsEveryoneReady() const;

    void Fail(const std::string& reason);
    void Log(const std::string& text) const;
};
