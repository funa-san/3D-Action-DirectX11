/**
 * @file MultiplayerManager.h
 * @brief マルチプレイの窓口（シングルトン）
 * @details
 * 外からはこのクラスだけを使う。中身は担当ごとのクラスに任せ、届いたものを振り分ける。
 * - ServerConnection : 接続・入室・生存確認・時計合わせ
 * - LobbyRoom        : 部屋の参加者・準備状態・レースの並び順
 * - RemoteCarSync    : 他車の反映・表示と、先読みのずれの計測
 * - CarSendScheduler : 自車の状態をいつ送るか（決まった間隔と、操作が変わった瞬間）
 * このクラスに残るのは、TCPの振り分け・レースの進行（開始・GOの時刻・ゴール報告・着順）・自車の送信。
 * 接続とロビーはTCP、座標同期はUDP。入室・開始・GOの時刻・着順はサーバーが決める
 */
#pragma once
#include "ServerConnection.h"
#include "NetworkDiagnostics.h"
#include "NetworkConfig.h"
#include "TransformData.h"
#include "ICarInput.h"
#include "LobbyRoom.h"
#include "RemoteCarSync.h"
#include "CarSendScheduler.h"

#include <d3d11.h>
#include <cstdint>
#include <optional>
#include <vector>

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

    bool IsOnlineMode() const { return m_connection.IsOnline(); }                    ///< 接続中か
    ConnectionState GetConnectionState() const { return m_connection.GetState(); }   ///< 接続状態
    JoinRejectReason GetRejectReason() const { return m_connection.GetRejectReason(); } ///< 入室拒否の理由

    // ---- ロビー ----
    /// @brief 受信・生存確認・時計合わせを行う（ロビーで毎フレーム呼ぶ）
    void UpdateLobby();

    /// @brief 自分の準備状態を切り替えて送る
    void SendReadySignal();

    /// @brief ホストとして開始を要求する（判定はサーバー）
    void SendGameStartSignal();

    /// @brief 開始通知を受け取ったか
    bool IsGameStarted() const { return m_room.IsRaceStarted(); }

    /// @brief ロビーとレースの状態をすべて破棄する
    void ResetLobbyState();

    /// @brief リザルトから再戦のロビーへ戻る
    void ResetForRematch();

    int GetRoomMemberCount() const { return static_cast<int>(m_room.GetPlayers().size()); } ///< 部屋の人数
    int GetTargetPlayerCount() const { return m_config.targetPlayerCount; }                 ///< 最大人数（表示用）
    int GetReadyMemberCount() const { return m_room.GetReadyCount(); }                      ///< 準備完了の人数
    const std::vector<uint8_t>& GetPlayersInRoom() const { return m_room.GetPlayers(); }    ///< 入室順の参加者
    bool IsPlayerReady(uint8_t id) const { return m_room.IsReady(id); }                     ///< 準備完了か
    bool IsHost() const { return m_room.IsHost(GetMyClientId()); }                          ///< 自分がホストか
    uint8_t GetMyClientId() const { return m_connection.GetMyClientId(); }                  ///< 自分のID

    // ---- レース ----
    /**
     * @brief 他車の状態を受信して反映する（レース中に毎フレーム、物理の前に呼ぶ）
     * @details 物理の前に呼ぶと、衝突判定で他車の最新の状態を使える
     * @param device 他車モデルの生成に使う
     * @param allScale 車全体の拡大率（他車を自車と同じ大きさにする）
     * @param baseTransforms 車パーツの基準姿勢
     */
    void ReceiveGameState(ID3D11Device* device, float allScale, const CarPartsTransforms& baseTransforms);

    /**
     * @brief 自車の状態を、送る時なら送る（レース中に毎フレーム、物理と周回の判定の後に呼ぶ）
     * @details 物理の直後に呼ぶと、できたての状態を送れる（物理の前だと1フレーム分古くなる）。
     * 送るかどうかは CarSendScheduler が決める
     * @param local 自車の状態（位置と進行度は、同じ物理の結果から求めたもの）
     */
    void SendLocalCar(const LocalCarSnapshot& local);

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
    const RemoteCarSync::CarMap& GetNetworkCars() const { return m_remoteCars.GetCars(); }

    /// @brief 自分のスタートグリッド番号（0〜3）
    int GetMyGridIndex() const;

    /**
     * @brief レース開始時点の並び順を取得する
     * @return 0〜3。いなければ -1
     */
    int GetRaceSlot(uint8_t id) const { return m_room.GetRaceSlot(id); }

    /**
     * @brief 他車を描く時刻の姿勢にする（レース中に毎フレーム、物理の後に呼ぶ）
     * @details 自車の表示と同じ時刻にそろえる。時刻の決め方は RemoteCarSync::UpdateDisplay
     * @param frameNowMs このフレームの現在時刻
     */
    void UpdateRemoteCars(uint32_t frameNowMs) { m_remoteCars.UpdateDisplay(frameNowMs); }

    /// @brief 他車を描画する
    void Draw(ID3D11DeviceContext* context, DirectX::XMMATRIX view, DirectX::XMMATRIX proj);

    // ---- デバッグ ----
    void DrawDebugGUI();                                                              ///< 通信デバッグUIを描画する
    float GetCurrentPing() const { return m_diagnostics.GetCurrentPing(); }           ///< 最新のRTT(ms)
    const float* GetPingHistory() const { return m_diagnostics.GetPingHistory(); }    ///< RTTの履歴
    int GetPingHistoryOffset() const { return m_diagnostics.GetPingHistoryOffset(); } ///< 履歴の書き込み位置

private:
    static constexpr uint32_t START_REQUEST_INTERVAL_MS = 500; ///< 開始要求の最短間隔

    ServerConnection m_connection;    ///< 接続・入室・生存確認・時計合わせ
    NetworkDiagnostics m_diagnostics; ///< 通信の計測と、悪い回線の再現
    NetworkConfig m_config;           ///< 接続先と人数の設定
    LobbyRoom m_room;                 ///< 部屋の参加者・準備状態・レースの並び順（サーバーの通知の写し）
    RemoteCarSync m_remoteCars;       ///< 他車の反映・表示と、先読みのずれの計測

    // ---- ロビー ----
    uint32_t m_lastStartRequestMs = 0; ///< 最後に開始を要求した時刻

    // ---- レース ----
    ReceivedPackets m_received;                   ///< 毎フレーム使い回す受信結果
    CarSendScheduler m_sendScheduler;             ///< 自車の状態をいつ送るか
    bool m_hasGoTime = false;                     ///< GOの時刻が届いたか
    uint32_t m_goLocalMs = 0;                     ///< GOのローカル時刻
    bool m_hasReportedFinish = false;             ///< ゴールを報告したか
    std::optional<PacketRaceResult> m_raceResult; ///< サーバーが確定した着順

    /// 最後に送った自車の状態（デバッグの改ざんテストで、本物をもとに1か所だけ変えて送るため）
    PacketCarUpdate m_lastSentCarUpdate{};

    // ---- TCPの振り分け ----
    void UpdateConnection();                                      ///< TCPを受信して振り分け、接続が続いているか確かめる
    void HandleTcpPacket(const std::vector<char>& packetData);    ///< 届いたTCPパケットを種類ごとに処理する
    void OnJoinAccepted(const std::vector<char>& packetData);     ///< 入室許可（IDとトークンを受け取る）
    void OnJoinRejected(const std::vector<char>& packetData);     ///< 入室拒否
    void OnReadyPacket(const std::vector<char>& packetData);      ///< 準備状態・開始通知
    void OnCountdownPacket(const std::vector<char>& packetData);  ///< GOの時刻の通知
    void OnRaceResultPacket(const std::vector<char>& packetData); ///< 確定した着順
    void OnRaceStarted();                                         ///< 開始通知を受けた時の初期化

    // ---- ロビー ----
    void RemovePlayerFromRoom(uint8_t id); ///< 参加者と、その人の車を取り除く

    // ---- UDP ----
    void SendPingIfDue();        ///< 時計合わせのPingを送る（送ったら帯域に数える）
    void ReceiveUdp(float dt);   ///< UDPを受信し、帯域とRTTを記録する
    void QueueReceivedPackets(); ///< 受信した座標を、人工レイテンシとロスを掛けて他車の処理へ渡す

    // ---- レース同期 ----
    void ClearRaceSyncState();                             ///< レースごとの同期状態を破棄する
    void SendLocalCarState(const LocalCarSnapshot& local); ///< 自車の状態を送る

    /// @brief 先読みのずれと一緒に残す条件（この端末に掛けている悪い回線の再現）
    PredictionErrorMeter::Conditions GetMeasureConditions() const;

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


    /**
     * @brief 不正対策の確認用に、トークンだけ違う座標を1回送る（デバッグビルドのみ）
     * @details 同じ回線にいる他人が、このIDを名乗って送ってきた場合の再現
     */
    void DebugSendCarUpdateWithWrongToken();
#endif

    MultiplayerManager() = default;
    ~MultiplayerManager() = default;
    MultiplayerManager(const MultiplayerManager&) = delete;
    MultiplayerManager& operator=(const MultiplayerManager&) = delete;
};