/**
 * @file MultiplayerManager.h
 * @brief マルチプレイの通信を統括するシングルトン
 * @details 接続とロビーはTCP、座標同期はUDP。入室・開始・GOの時刻・着順はサーバーが決める
 */
#pragma once
#include "NetworkManager.h"
#include "TcpNetworkManager.h"
#include "NetworkDiagnostics.h"
#include "NetworkConfig.h"
#include "NetworkCar.h"
#include "ClockSync.h"
#include "TransformData.h"
#include "PredictionErrorMeter.h"
#include "CarPhysics.h"

#include <d3d11.h>
#include <unordered_map>
#include <memory>
#include <optional>
#include <string>
#include <vector>
#include <queue>
#include <chrono>
#include <array>

 /// @brief 車体と各タイヤのベーストランスフォーム
struct CarPartsTransforms
{
    TransformData body;
    TransformData wheelFL;
    TransformData wheelFR;
    TransformData wheelRL;
    TransformData wheelRR;
};

/// @brief 1フレーム分の自車の状態
struct LocalCarSnapshot
{
    TransformData transform;   ///< 位置・回転・スケール
    uint32_t stateTimeMs = 0;  ///< この状態を物理が計算した時刻（ローカル時計）
    float velX = 0.0f;         ///< 速度X
    float velZ = 0.0f;         ///< 速度Z
    CarInputState input;       ///< この状態を計算したときの操作（受け手が同じ物理で先読みする）
    bool  isOnRoad = false;    ///< 道路上か
    bool  isFinished = false;  ///< 完走したか
    float raceProgress = 0.0f; ///< スタートからの進行度
};

/// @brief 人工レイテンシ用に反映時刻を付けたパケット
template <typename T>
struct DelayedPacket
{
    T packet;                                          ///< パケット本体
    std::chrono::steady_clock::time_point releaseTime; ///< 反映する時刻
};

/// @brief サーバーとの接続状態
enum class ConnectionState
{
    Offline,  ///< ソロ、または未接続
    Online,   ///< 接続中
    Rejected, ///< 入室を断られた
    Lost,     ///< 通信が途絶えた
};

class MultiplayerManager
{
public:
    static constexpr int HISTORY_SIZE = NetworkDiagnostics::HISTORY_SIZE; ///< グラフのサンプル数

    /// @brief インスタンスを取得する
    static MultiplayerManager& Instance()
    {
        static MultiplayerManager instance;
        return instance;
    }

    /// @brief 設定の読み込みとIDの生成（ロビーに入るたびに呼ぶ）
    void Init();

    // ---- 接続 ----
    /**
     * @brief サーバーへ接続して入室を要求する
     * @return 接続できたら true（入室の可否は後から届く）
     */
    bool StartOnline();

    /// @brief 切断してオフラインに戻す
    void LeaveOnline();

    bool IsOnlineMode() const { return m_connectionState == ConnectionState::Online; } ///< 接続中か
    ConnectionState GetConnectionState() const { return m_connectionState; }           ///< 接続状態
    JoinRejectReason GetRejectReason() const { return m_rejectReason; }                ///< 入室拒否の理由

    // ---- ロビー ----
    /// @brief 受信・生存確認・時計合わせを行う（ロビーで毎フレーム呼ぶ）
    void UpdateLobby();

    /// @brief 自分の準備状態を切り替えて送る
    void SendReadySignal();

    /// @brief ホストとして開始を要求する（判定はサーバー）
    void SendGameStartSignal();

    /// @brief 開始通知を受け取ったか
    bool IsGameStarted() const { return m_isGameStarted; }

    /// @brief ロビーとレースの状態をすべて破棄する
    void ResetLobbyState();

    /// @brief リザルトから再戦のロビーへ戻る
    void ResetForRematch();

    int GetRoomMemberCount() const { return static_cast<int>(m_playersInRoom.size()); } ///< 部屋の人数
    int GetTargetPlayerCount() const { return m_config.targetPlayerCount; }             ///< 最大人数（表示用）
    int GetReadyMemberCount() const;                                                    ///< 準備完了の人数
    const std::vector<uint8_t>& GetPlayersInRoom() const { return m_playersInRoom; }    ///< 入室順の参加者
    bool IsPlayerReady(uint8_t id) const;                                               ///< 準備完了か
    bool IsHost() const;                                                                ///< 自分がホストか
    uint8_t GetMyClientId() const { return m_myClientId; }                              ///< 自分のID

    // ---- レース ----
    /**
     * @brief 自車の送信と他車の受信・更新を行う（レース中に毎フレーム呼ぶ）
     * @param device 他車モデルの生成に使う
     * @param local 自車の状態
     * @param baseTransforms 車パーツの基準姿勢
     */
    void SyncGameState(ID3D11Device* device, const LocalCarSnapshot& local, const CarPartsTransforms& baseTransforms);

    /// @brief レース画面の読み込み完了を伝える（GameScene の初期化後に呼ぶ）
    void NotifyLoadComplete();

    /**
     * @brief GOのローカル時刻を取得する
     * @return まだ届いていなければ nullopt
     */
    std::optional<uint32_t> GetGoLocalTime() const;

    /**
     * @brief ゴールタイムをサーバーへ報告する（1レースに1回）
     * @param raceTimeMs GOからゴールまでの時間
     */
    void ReportFinish(uint32_t raceTimeMs);

    /// @brief サーバーが確定した着順（まだ届いていなければ空）
    const std::optional<PacketRaceResult>& GetRaceResult() const { return m_raceResult; }

    /// @brief 他車の一覧
    const std::unordered_map<uint8_t, std::unique_ptr<NetworkCar>>& GetNetworkCars() const { return m_networkCars; }

    /// @brief 自分のスタートグリッド番号（0〜3）
    int GetMyGridIndex() const;

    /**
     * @brief レース開始時点の並び順を取得する
     * @return 0〜3。いなければ -1
     */
    int GetRaceSlot(uint8_t id) const;

    /// @brief 他車を描画する
    void Draw(ID3D11DeviceContext* context, DirectX::XMMATRIX view, DirectX::XMMATRIX proj);

    // ---- デバッグ ----
    void DrawDebugGUI();                                                              ///< 通信デバッグUIを描画する
    float GetCurrentPing() const { return m_diagnostics.GetCurrentPing(); }           ///< 最新のRTT(ms)
    float GetSendRateHz() const { return m_sendRateHz; }                              ///< 座標の送信レート
    const float* GetPingHistory() const { return m_diagnostics.GetPingHistory(); }    ///< RTTの履歴
    int GetPingHistoryOffset() const { return m_diagnostics.GetPingHistoryOffset(); } ///< 履歴の書き込み位置

private:
    static constexpr uint32_t HEARTBEAT_INTERVAL_MS = 1000;     ///< 生存確認の間隔
    static constexpr uint32_t CONNECTION_TIMEOUT_MS = 10000;    ///< 無応答で切断とみなす時間
    static constexpr uint32_t START_REQUEST_INTERVAL_MS = 500;  ///< 開始要求の最短間隔
    static constexpr uint32_t MAX_TRUSTED_PACKET_AGE_MS = 1000; ///< これより古い送信時刻は時計のずれとみなす

    NetworkManager m_udpManager;
    TcpNetworkManager m_tcpManager;
    NetworkDiagnostics m_diagnostics;
    NetworkConfig m_config;
    ClockSync m_clockSync;
    PredictionErrorMeter m_predictionMeter; ///< 他車の先読みがどれだけ外れたかを測る

    // ---- 接続 ----
    ConnectionState m_connectionState = ConnectionState::Offline;
    JoinRejectReason m_rejectReason = JoinRejectReason::RoomFull;
    uint8_t m_myClientId = 0;
    uint32_t m_lastServerResponseMs = 0; ///< サーバーから最後に何か届いた時刻
    uint32_t m_lastHeartbeatSentMs = 0;
    uint32_t m_lastStartRequestMs = 0;
    uint32_t m_lastPingSentMs = 0;

    // ---- ロビー ----
    std::vector<uint8_t> m_playersInRoom;                 ///< 部屋の全員（入室順）
    std::unordered_map<uint8_t, bool> m_playerReadyState; ///< 準備状態
    bool m_isGameStarted = false;
    std::vector<uint8_t> m_raceRoster;                    ///< 開始時点の並び（途中で抜けてもずれない）

    // ---- レース同期 ----
    std::unordered_map<uint8_t, std::unique_ptr<NetworkCar>> m_networkCars;
    ReceivedPackets m_received;                   ///< 毎フレーム使い回す受信結果
    float m_sendRateHz = 30.0f;                   ///< 座標の送信レート（ドリフト中の向きの変化を追えるよう30Hz）
    float m_sendTimer = 0.0f;
    bool m_hasGoTime = false;                     ///< GOの時刻が届いたか
    uint32_t m_goLocalMs = 0;                     ///< GOのローカル時刻
    bool m_hasReportedFinish = false;             ///< ゴールを報告したか
    std::optional<PacketRaceResult> m_raceResult; ///< サーバーが確定した着順

    /// 他車の表示に使う先読みの方式（計測で一番ずれが小さかった円弧を既定にする）
    RemotePrediction::Mode m_predictionMode = RemotePrediction::Mode::ArcCourse;


    /// 他車の先読みに使う車の性能（全員が同じ car_physics.json を読む）
    CarPhysicsParams m_carParams;


    /// 最後に送った自車の状態（デバッグの改ざんテストで、本物をもとに1か所だけ変えて送るため）
    PacketCarUpdate m_lastSentCarUpdate{};

    // ---- 人工レイテンシ ----
    std::queue<DelayedPacket<PacketCarUpdate>> m_delayedCarUpdates;

    // ---- 接続管理 ----
    void UpdateConnection();                                      ///< TCP受信・生存確認・切断検知
    void PollTcp();                                               ///< 届いたTCPパケットを種類ごとに処理する
    void OnJoinAccepted(uint8_t assignedId);                      ///< 入室許可
    void OnJoinRejected(const std::vector<char>& packetData);     ///< 入室拒否
    void OnReadyPacket(const std::vector<char>& packetData);      ///< 準備状態・開始通知
    void OnCountdownPacket(const std::vector<char>& packetData);  ///< GOの時刻の通知
    void OnRaceResultPacket(const std::vector<char>& packetData); ///< 確定した着順
    void OnRaceStarted();                                         ///< 開始通知を受けた時の初期化
    void OnConnectionLost();                                      ///< 切断が分かった時の後始末
    void CloseSockets();                                          ///< ソケットを閉じる

    // ---- ロビー ----
    void AddPlayerToRoom(uint8_t id);      ///< 参加者を追加する
    void RemovePlayerFromRoom(uint8_t id); ///< 参加者と、その人の車を取り除く
    bool IsInRoom(uint8_t id) const;       ///< 部屋にいるか

    // ---- UDP ----
    void SendPingIfDue();        ///< 時計合わせに必要な間隔でPingを送る
    void ReceiveUdp(float dt);   ///< UDPを受信し、Pingを時計合わせに使う
    void QueueReceivedPackets(); ///< 受信した座標を反映待ちに積む

    /**
     * @brief パケットが送信されてから今までの時間を求める
     * @param packet 届いたパケット
     * @param nowServerMs 現在のサーバー時刻
     * @return 経過時間(ms)。時計が合っていないなど信用できなければ 0
     */
    uint32_t GetPacketAgeMs(const PacketCarUpdate& packet, uint32_t nowServerMs) const;

    // ---- レース同期 ----
    void ClearRaceSyncState();                                                                               ///< レースごとの同期状態を破棄する
    void SendLocalCarState(const LocalCarSnapshot& local);                                                   ///< 自車の状態を送る
    void ApplyDelayedPackets(ID3D11Device* device, float allScale, const CarPartsTransforms& baseTransforms); ///< 反映時刻が来たパケットを他車へ適用する
    void UpdateNetworkCars(float dt);                                                                        ///< 他車の予測移動と補間を進める

#ifdef _DEBUG
    /**
     * @brief 不正対策の確認用に、偽のゴール報告を送る（デバッグビルドのみ）
     * @param raceTimeMs 報告するゴールタイム
     */
    void DebugSendFakeFinishReport(uint32_t raceTimeMs);

    /**
     * @brief 不正対策の確認用に、自車の状態を1か所だけ改ざんして送る（デバッグビルドのみ）
     * @param breakPosition true なら位置を NaN に、false なら速度をありえない値にする
     */
    void DebugSendTamperedCarUpdate(bool breakPosition);
#endif

    MultiplayerManager() = default;
    ~MultiplayerManager();
    MultiplayerManager(const MultiplayerManager&) = delete;
    MultiplayerManager& operator=(const MultiplayerManager&) = delete;
};