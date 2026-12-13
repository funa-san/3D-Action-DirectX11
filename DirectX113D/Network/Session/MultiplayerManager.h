/**
 * @file MultiplayerManager.h
 * @brief マルチプレイの窓口（シングルトン）
 * @details
 * 外からはこのクラスだけを使う。中身は担当ごとのクラスに任せ、届いたものを振り分ける。
 * - ServerConnection    : 接続・入室・生存確認・時計合わせ
 * - LobbyRoom           : 部屋の参加者・準備状態・レースの並び順
 * - RemoteCarSync       : 他車の受信（届いた状態を、古いものを除いてゲームの型に直す）
 * - CarSendScheduler    : 自車の状態をいつ送るか（決まった間隔・操作が変わった瞬間・受け手の画面での外れ）
 * - SenderDeadReckoning : 受け手と同じ外挿を自分でも走らせ、受け手の画面での外れを測る
 * - ItemSync            : アイテムの請求をパケットにして預かり、サーバーの結果をゲームの型に直す
 * - ServerLogInbox      : サーバーのコンソールから届いたログをためる（画面の「サーバー」タブで読む）
 * このクラスに残るのは、TCPの振り分け・レースの進行（開始・GOの時刻・ゴール報告・着順）・自車の送信。
 * 接続とロビーはTCP、座標同期はUDP。入室・開始・GOの時刻・着順はサーバーが決める。
 * 描画は知らない。他車の GameObject と表示はゲーム側（RemoteCarManager）が持つ
 * ゲーム側は、このクラスを直接知らず、レース中は IRaceNetwork、ロビーでは ILobbyNetwork、
 * 切れた時のお知らせには IConnectionStatus を通して使う。
 * このクラスを名指しするのは、窓口を組み立てる Application と、中身を見せる開発用の画面だけ
 */
#pragma once
#include "Network/Session/IRaceNetwork.h"
#include "Network/Session/ILobbyNetwork.h"
#include "Network/Session/IConnectionStatus.h"
#include "Network/Session/ServerConnection.h"
#include "Network/Diagnostics/NetworkDiagnostics.h"
#include "Network/Session/NetworkConfig.h"
#include "Engine/Utility/TransformData.h"
#include "Domain/Car/CarInputState.h"
#include "Network/Session/LobbyRoom.h"
#include "Network/Sync/RemoteCarSync.h"
#include "Domain/Car/RemoteCarState.h"
#include "Domain/Race/RaceResult.h"
#include "Network/Sync/CarSendScheduler.h"
#include "Network/Sync/SenderDeadReckoning.h"
#include "Network/Sync/ItemSync.h"
#include "Domain/Item/ItemOutcome.h"
#include "Network/Sync/OilSync.h"
#include "Network/Diagnostics/ServerLogInbox.h"

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

class MultiplayerManager : public IRaceNetwork, public ILobbyNetwork, public IConnectionStatus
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
    void Init() override;

    // ---- 接続 ----
    /**
     * @brief サーバーへ接続して入室を要求する
     * @param carParamsHash 車の性能のハッシュ（CarPhysics::HashParams。全員が同じ性能かをサーバーが確かめる）
     * @param courseHash 道の形のハッシュ（StageManager::GetCourseHash。サーバーの道の形と同じかを確かめる）
     * @return 接続できたら true（入室の可否は後から届く）
     */
    bool StartOnline(uint32_t carParamsHash, uint32_t courseHash) override;

    /// @brief 切断してオフラインに戻す
    void LeaveOnline() override;

    bool IsOnlineMode() const override { return m_connection.IsOnline(); }                    ///< 接続中か
    ConnectionState GetConnectionState() const override { return m_connection.GetState(); }   ///< 接続状態
    JoinRejectReason GetRejectReason() const override { return m_connection.GetRejectReason(); } ///< 入室拒否の理由

    // ---- ロビー ----
    /// @brief 受信・生存確認・時計合わせを行う（ロビーで毎フレーム呼ぶ）
    void UpdateLobby() override;

    /// @brief 自分の準備状態を切り替えて送る
    void SendReadySignal() override;

    /// @brief ホストとして開始を要求する（判定はサーバー）
    void SendGameStartSignal() override;

    /// @brief 開始通知を受け取ったか
    bool IsGameStarted() const override { return m_room.IsRaceStarted(); }

    /// @brief ロビーとレースの状態をすべて破棄する
    void ResetLobbyState();

    /// @brief リザルトから再戦のロビーへ戻る
    void ResetForRematch() override;

    int GetRoomMemberCount() const override { return static_cast<int>(m_room.GetPlayers().size()); } ///< 部屋の人数
    int GetTargetPlayerCount() const override { return m_config.targetPlayerCount; }                 ///< 最大人数（表示用）
    int GetReadyMemberCount() const override { return m_room.GetReadyCount(); }                      ///< 準備完了の人数
    const std::vector<uint8_t>& GetPlayersInRoom() const override { return m_room.GetPlayers(); }    ///< 入室順の参加者
    bool IsPlayerReady(uint8_t id) const override { return m_room.IsReady(id); }                     ///< 準備完了か
    bool IsHost() const override { return m_room.IsHost(GetMyClientId()); }                          ///< 自分がホストか
    uint8_t GetMyClientId() const override { return m_connection.GetMyClientId(); }                  ///< 自分のID

    // ---- レース ----
       /**
     * @brief 受信して、反映時刻が来た他車の状態を取り出す（レース中に毎フレーム、物理の前に呼ぶ）
     * @details 取り出した状態は GetArrivedCarStates で読む。物理の前に呼ぶと、衝突判定で他車の最新の状態を使える
     */
    void ReceiveGameState() override;

    /// @brief このフレームに届いた他車の状態（ReceiveGameState で入れ替わる）
    const std::vector<RemoteCarState>& GetArrivedCarStates() const override { return m_arrivedCarStates; }

    /**
     * @brief このフレームに届いた他車のパケット（悪い回線の再現を掛ける前。ReceiveGameState で入れ替わる）
     * @details リプレイの記録に使う。本物の回線で届いたタイミングをそのまま残すため、人工の遅れやロスを掛ける前のものを渡す
     */
    const std::vector<CapturedCarPacket>& GetCapturedCarPackets() const override { return m_capturedCarPackets; }

    /**
     * @brief 自車の状態を、送る時なら送る（レース中に毎フレーム、物理と周回の判定の後に呼ぶ）
     * @details 物理の直後に呼ぶと、できたての状態を送れる（物理の前だと1フレーム分古くなる）。
     * 送るかどうかは CarSendScheduler が決める
     * @param local 自車の状態（位置と進行度は、同じ物理の結果から求めたもの）
     */
    void SendLocalCar(const LocalCarSnapshot& local) override;

    /// @brief このフレームに送った自車のパケット（SendLocalCar で入れ替わる。リプレイの記録に使う）
    const std::vector<SentCarPacket>& GetSentCarPackets() const override { return m_sentCarPackets; }

    /**
     * @brief 受け手の画面での外れを測る外挿に使う、車の性能を設定する（レース画面の初期化で呼ぶ）
     * @param params 車の性能（他車の外挿と同じ値。全員が同じ car_physics.json を読む）
     */
    void SetCarParams(const CarPhysicsParams& params) override;

    /// @brief レース画面の読み込み完了を伝える（GameScene の初期化後に呼ぶ）
    void NotifyLoadComplete() override;

    /**
     * @brief GOのローカル時刻を取得する
     * @return まだ届いていなければ nullopt
     */
    std::optional<uint32_t> GetGoLocalTime() const override;

    /**
     * @brief GOのサーバー時刻を取得する（リプレイで、記録した時のサーバー時刻を再生の時刻から求めるのに使う）
     * @return まだ届いていなければ nullopt
     */
    std::optional<uint32_t> GetGoServerTime() const override;

    /**
     * @brief ゴールタイムをサーバーへ報告する（1レースに1回）
     * @param raceTimeMs GOからゴールまでの時間
     */
    void ReportFinish(uint32_t raceTimeMs) override;

    /// @brief サーバーが確定した着順（まだ届いていなければ空）
    const std::optional<RaceResult>& GetRaceResult() const override { return m_raceResult; }

    // ---- 時計 ----
    bool IsClockSynced() const override { return m_connection.GetClock().IsSynced(); }     ///< サーバーとの時計合わせが済んだか
    uint32_t GetBestRttMs() const override { return m_connection.GetClock().GetBestRttMs(); } ///< 時計合わせに採用している往復の時間

    // ---- アイテム ----
    /**
     * @brief アイテムの箱に触れたことを、サーバーに伝える（取ったかはサーバーが触れた時刻で決める）
     * @details 悪い回線の再現をしていれば、人工の遅れだけ待ってから送る（この端末の上りが遅い時の再現）
     * @param boxId 触れた箱
     * @param touchLocalMs 触れたローカル時刻（物理のステップの中で補間した値）
     */
    void SendItemClaim(uint8_t boxId, uint32_t touchLocalMs) override;

    /// @brief このフレームに届いたアイテムの取り合いの結果（ReceiveGameState で入れ替わる）
    const std::vector<ItemOutcome>& GetItemOutcomes() const override { return m_itemOutcomes; }

    /**
     * @brief オイルを置いたことをサーバーに伝える（自分の画面には、呼ぶ側がもう出してある）
     * @param placeSeq 自分が付けた番号（返ってきたオイルと結び付ける）
     * @param pos 置いた場所
     * @param placeLocalMs 置いたローカル時刻
     */
    void SendOilPlace(uint8_t placeSeq, const DirectX::XMFLOAT3& pos, uint32_t placeLocalMs) override;

    /**
     * @brief オイルを踏んだことをサーバーに伝える（滑るのは、呼ぶ側がもう始めている）
     * @param oilId 踏んだオイル
     * @param hitLocalMs 踏んだローカル時刻（物理のステップの時刻）
     */
    void SendOilHit(uint16_t oilId, uint32_t hitLocalMs) override;

    /// @brief このフレームに届いた、置かれたオイル（ReceiveGameState で入れ替わる）
    const std::vector<OilPlacement>& GetOilPlacements() const override { return m_oilPlacements; }

    /// @brief このフレームに届いた、誰かが滑った知らせ（ReceiveGameState で入れ替わる）
    const std::vector<OilHitNotice>& GetOilHits() const override { return m_oilHits; }

    /// @brief アイテムの請求の記録（通信モニターに出す）
    const ItemSync& GetItemSync() const { return m_itemSync; }
    const ReliableChannel& GetReliableChannel() const { return m_connection.GetReliableChannel(); } ///< RUDP の記録（通信モニターに出す）
    ItemTransport GetItemTransport() const { return m_connection.GetItemTransport(); }              ///< アイテムの知らせの送り方

    // ---- サーバーのログ ----
    /// @brief サーバーのコンソールから届いたログ（入室してから。IP アドレスはサーバー側で伏せてある）
    const ServerLogInbox& GetServerLog() const { return m_serverLog; }

    // ---- 部屋（定員 ROOM_CAPACITY は ILobbyNetwork にある） ----
    /// @brief 今いる部屋の番号（0〜ROOM_COUNT-1。まだどの部屋にも入っていなければ NO_ROOM）
    uint8_t GetMyRoomId() const override { return m_myRoomId; }

    /// @brief どこかの部屋に入っているか
    bool IsInRoom() const override { return m_myRoomId != NO_ROOM; }

    /// @brief サーバーに入室できているか（部屋を選べる状態か）
    bool IsJoinedServer() const { return m_connection.IsJoined(); }

    /// @brief 部屋に入る返事を待っているか
    bool IsEnteringRoom() const override { return m_isEnteringRoom; }

    /// @brief サーバーから届いた部屋の一覧（まだ届いていなければ空。添字が部屋の番号）
    const std::optional<std::array<RoomSummary, ROOM_COUNT>>& GetRoomSummaries() const override { return m_roomSummaries; }

    /**
     * @brief 部屋に入る（入れたかは後から届く。入れなかった理由は TakeRoomEnterRejection で読む）
     * @param roomId 部屋の番号（NO_ROOM ならおまかせ：ロビー中で空きのある、一番人の多い部屋）
     */
    void EnterRoom(uint8_t roomId) override;

    /// @brief 部屋を出て一覧に戻る（レースが始まった後は出られない）
    void LeaveRoom() override;

    /// @brief 部屋に入れなかった理由を1回だけ取り出す（無ければ空）
    std::optional<JoinRejectReason> TakeRoomEnterRejection() override;

    /// @brief 自分のスタートグリッド番号（0〜3）
    int GetMyGridIndex() const override;

    /**
     * @brief レース開始時点の並び順を取得する
     * @return 0〜3。いなければ -1
     */
    int GetRaceSlot(uint8_t id) const override { return m_room.GetRaceSlot(id); }

    // ---- デバッグ ----
    /// @brief 通信の計測と悪い回線の再現（ゲーム側が、計測の条件とゴーストの表示を読む）
    const NetworkDiagnostics& GetDiagnostics() const { return m_diagnostics; }

    // ---- 通信モニター ----
    const ClockSync& GetClock() const { return m_connection.GetClock(); }                  ///< サーバーとの時計合わせ
    const CarSendScheduler& GetSendScheduler() const { return m_sendScheduler; }           ///< 自車の送信（回数と、受け手の画面での外れ）
    int GetMalformedPacketCount() const { return m_connection.GetMalformedPacketCount(); } ///< 壊れていたパケットの数
    int GetStalePacketCount() const { return m_remoteCars.GetStalePacketCount(); }         ///< 遅れて届き、捨てた古いパケットの数
    PeerLinkStats GetPeerLinkStats(uint8_t id) const override { return m_remoteCars.GetLinkStats(id); } ///< 相手1人ぶんの回線の様子（遅れとロス。受け手が測った値）

    void DrawDebugGUI();                                                              ///< 通信デバッグUIを描画する
    float GetCurrentPing() const override { return m_diagnostics.GetCurrentPing(); }  ///< 最新のRTT(ms)
    const float* GetPingHistory() const { return m_diagnostics.GetPingHistory(); }    ///< RTTの履歴
    int GetPingHistoryOffset() const { return m_diagnostics.GetPingHistoryOffset(); } ///< 履歴の書き込み位置

private:
    static constexpr uint32_t START_REQUEST_INTERVAL_MS = 500; ///< 開始要求の最短間隔

    ServerConnection m_connection;    ///< 接続・入室・生存確認・時計合わせ
    NetworkDiagnostics m_diagnostics; ///< 通信の計測と、悪い回線の再現
    uint32_t m_lastReceiveMs = 0;     ///< 前回 UDP を受信した時刻（帯域を、実際に経った時間で割るため。0 はまだ受信していない）
    NetworkConfig m_config;           ///< 接続先と人数の設定
    LobbyRoom m_room;                 ///< 部屋の参加者・準備状態・レースの並び順（サーバーの通知の写し）
    size_t m_loggedRoomSize = 0;      ///< 参加者の一覧をログに出した時の人数（変わった時だけ出す。開発ビルドだけで使う）
    RemoteCarSync m_remoteCars;       ///< 他車の受信（古いものを除いて、ゲームの型に直す）
    std::vector<RemoteCarState> m_arrivedCarStates; ///< このフレームに届いた他車の状態
    std::vector<CapturedCarPacket> m_capturedCarPackets; ///< このフレームに届いた他車のパケット（悪い回線の再現を掛ける前）
    std::vector<SentCarPacket> m_sentCarPackets;         ///< このフレームに送った自車のパケット

    // ---- ロビー ----
    uint32_t m_lastStartRequestMs = 0; ///< 最後に開始を要求した時刻
    uint8_t m_myRoomId = NO_ROOM;      ///< 今いる部屋（サーバーが RoomEntered で知らせた番号）
    bool m_isEnteringRoom = false;     ///< 部屋に入る返事を待っている（二重に頼まないため）
    std::optional<JoinRejectReason> m_roomEnterRejection; ///< 部屋に入れなかった理由（ロビーが1回だけ読む）
    std::optional<std::array<RoomSummary, ROOM_COUNT>> m_roomSummaries; ///< 部屋の一覧（変わるたびに届く）

    // ---- レース ----
    ReceivedPackets m_received;                   ///< 毎フレーム使い回す受信結果
    CarSendScheduler m_sendScheduler;             ///< 自車の状態をいつ送るか
    SenderDeadReckoning m_senderDeadReckoning;    ///< 受け手と同じ外挿を自分でも走らせ、受け手の画面での外れを測る
    bool m_hasGoTime = false;                     ///< GOの時刻が届いたか
    uint32_t m_goLocalMs = 0;                     ///< GOのローカル時刻
    uint32_t m_goServerMs = 0;                    ///< GOのサーバー時刻（届いたまま）
    bool m_hasReportedFinish = false;             ///< ゴールを報告したか
    std::optional<RaceResult> m_raceResult;       ///< サーバーが確定した着順（ゲームの型に直したもの）

    // ---- アイテム ----
    ItemSync m_itemSync;                          ///< アイテムの請求と結果
    std::vector<ItemOutcome> m_itemOutcomes;      ///< このフレームに届いた取り合いの結果
    std::vector<PacketItemClaim> m_dueItemClaims; ///< 送る時刻が来た請求（毎フレーム使い回す）
    std::vector<OilPlacement> m_oilPlacements;    ///< このフレームに届いた、置かれたオイル
    std::vector<OilHitNotice> m_oilHits;          ///< このフレームに届いた、誰かが滑った知らせ

    // ---- サーバーのログ ----
    ServerLogInbox m_serverLog;                   ///< サーバーのコンソールから届いたログ

    /// 最後に送った自車の状態（デバッグの改ざんテストで、本物をもとに1か所だけ変えて送るため）
    PacketCarUpdate m_lastSentCarUpdate{};

    // ---- TCPの振り分け ----
    void UpdateConnection();                                      ///< TCPを受信して振り分け、接続が続いているか確かめる
    void HandleTcpPacket(const std::vector<char>& packetData);    ///< 届いたTCPパケットを種類ごとに処理する
    void OnJoinAccepted(const std::vector<char>& packetData);     ///< 入室許可（IDとトークンを受け取る）
    void OnJoinRejected(const std::vector<char>& packetData);     ///< 入室拒否
    void OnRoomListPacket(const std::vector<char>& packetData);   ///< 部屋の一覧
    void OnRoomEntered(const std::vector<char>& packetData);      ///< 部屋に入った
    void OnRoomEnterRejected(const std::vector<char>& packetData); ///< 部屋に入れなかった
    void OnReadyPacket(const std::vector<char>& packetData);      ///< 準備状態・開始通知
    void OnCountdownPacket(const std::vector<char>& packetData);  ///< GOの時刻の通知
    void OnRaceResultPacket(const std::vector<char>& packetData); ///< 確定した着順
    void OnItemResultPacket(const std::vector<char>& packetData); ///< アイテムの取り合いの結果
    void OnOilPlacedPacket(const std::vector<char>& packetData);  ///< オイルが置かれた
    void OnOilHitPacket(const std::vector<char>& packetData);     ///< 誰かがオイルで滑った
    void OnServerLogPacket(const std::vector<char>& packetData);  ///< サーバーのコンソールのログ1行
    void SendDueItemClaims();                                     ///< 送る時刻が来たアイテムの請求を送る
    void OnRaceStarted();                                         ///< 開始通知を受けた時の初期化

    // ---- ロビー ----
    void RemovePlayerFromRoom(uint8_t id); ///< 参加者と、その人の車を取り除く

    // ---- UDP ----
    void SendPingIfDue();        ///< 時計合わせのPingを送る（送ったら帯域に数える）
    void ReceiveUdp(uint32_t nowMs); ///< UDPを受信し、帯域とRTTを記録する（帯域は前回の受信からの実際の時間で割る）
    void QueueReceivedPackets(); ///< 受信した座標を、人工レイテンシとロスを掛けて他車の処理へ渡す

    // ---- レース同期 ----
    void ClearRaceSyncState();                                           ///< レースごとの同期状態を破棄する
    PacketCarUpdate BuildCarUpdate(const LocalCarSnapshot& local) const; ///< 自車の状態をパケットにする
    void SendCarUpdate(const PacketCarUpdate& packet);                   ///< 座標のパケットを送る

#if defined(_DEBUG) || defined(DRIFT_DEV_TOOLS)
    /**
     * @brief 不正対策の確認用に、偽のゴール報告を送る（デバッグビルドのみ）
     * @param raceTimeMs 報告するゴールタイム
     */
    void DebugSendFakeFinishReport(uint32_t raceTimeMs);

    /**
     * @brief 不正対策の確認用に、自車の状態を1か所だけ改ざんして送る（デバッグビルドのみ）
     * @param warpPosition true なら位置を1万先へ飛ばし、false なら速度をありえない値にする
     */
    void DebugSendTamperedCarUpdate(bool warpPosition);


    /**
     * @brief 不正対策の確認用に、トークンだけ違う座標を1回送る（デバッグビルドのみ）
     * @details 同じ回線にいる他人が、このIDを名乗って送ってきた場合の再現
     */
    void DebugSendCarUpdateWithWrongToken();
#endif

    MultiplayerManager() = default;
    ~MultiplayerManager() override = default;
    MultiplayerManager(const MultiplayerManager&) = delete;
    MultiplayerManager& operator=(const MultiplayerManager&) = delete;
};