/**
 * @file LocalBot.h
 * @brief ゲームの中で走る bot 1台分（PC1台で、自分を含めて最大4人のレースを見せるため）
 * @details
 * bot は「同じPCで動く、もう1人のプレイヤー」として作る。
 * - 通信は本物のクライアントと同じ ServerConnection（入室・生存確認・時計合わせ・トークン）。サーバーを通って自分の画面に届く
 * - 車は自分の車と同じ CarPhysics::Step で動かす。ハンドルとアクセル・ブレーキは BotDriver が決める（中心線をたどり、カーブの手前で減速）
 * - 送り方も自分の車と同じ（CarSendScheduler：30Hz＋操作が変わった瞬間＋受け手の画面での外れ）
 * - その上で、送る側に悪い回線（遅れ・揺れ・ロス）を bot ごとに掛ける（SimulatedLink）
 * こうすると、受け手（自分の画面）は人間の相手と同じ処理で bot を描くので、悪い回線の相手がどう見えるかをそのまま確かめられる。
 * 描画は持たない（車は、届いた座標から RemoteCarManager が描く）
 */
#pragma once
#include "Game/Bot/BotCourseLine.h"
#include "Game/Bot/BotDriver.h"
#include "Game/Bot/SoundCheckDriver.h"
#include "Domain/Car/CarPhysics.h"
#include "Network/Sync/CarSendScheduler.h"
#include "Network/Session/LobbyRoom.h"
#include "Game/Item/OilSpots.h"
#include "Network/Session/NetworkConfig.h"
#include "Network/Sync/SenderDeadReckoning.h"
#include "Network/Session/ServerConnection.h"
#include "Network/Diagnostics/SimulatedLink.h"

#include <cstdint>
#include <deque>
#include <optional>
#include <random>
#include <string>

/**
 * @brief bot のずる（サーバーの計算し直しが見つけられるかを確かめるため）
 * @details 入室した後にメモリの性能値を書き換えた、という想定。入室の時に送る性能のハッシュは公式のまま
 * （性能ファイルを書き換えるずるは、入室の時のハッシュの比較で止まる）。どれも今の検証（最高速の3倍まで）は通る
 */
enum class BotCheat : int
{
    None,         ///< ずるをしない
    TopSpeed,     ///< 最高速と加速を 1.2 倍
    Acceleration, ///< 加速を 2 倍
    TurnSpeed,    ///< 曲がる速さを 2 倍
    BoostAlways,  ///< ダッシュを持っていないのに、ずっとダッシュする
    IgnoreDirt,   ///< 道を外れても道の上だと言い張り、ダートで減速しない
};

/// @brief ずるをした性能（None なら元のまま）
CarPhysicsParams ApplyBotCheat(const CarPhysicsParams& params, BotCheat cheat);

/// @brief 音の同期の確認（SoundCheckDriver）で、この bot がすること
enum class SoundCheckRole
{
    None,  ///< 確認していない（いつもどおりコースを走る）
    Quiet, ///< その場で静かに止まっている（音を出す bot の邪魔をしない）
    Cue,   ///< その場で、決まったリズムで音の出る操作を繰り返す
};

/// @brief bot ごとの設定（画面から変えられる）
struct LocalBotSettings
{
    int delayMs = 0;           ///< 送る座標を遅らせる時間
    int jitterMs = 0;          ///< 遅れに足す揺れの最大
    float lossPercent = 0.0f;  ///< 送る座標を捨てる割合（%）
    float speedPercent = 100.0f; ///< 出していい最高速の割合（%）。bot ごとに変えて、並んだまま走らないようにする（カーブではこれより遅くなる）
    BotCheat cheat = BotCheat::None; ///< ずる（レース中にも切り替えられる）
};

/// @brief 画面に出す bot の様子
struct LocalBotStatus
{
    const char* phaseText = "";   ///< 今していること
    uint8_t clientId = 0;         ///< サーバーが決めた ID
    int gridIndex = -1;           ///< スタートの並び（レースが始まるまで -1）
    float raceProgress = 0.0f;    ///< 進行度（周）
    float speed = 0.0f;           ///< 速さ（1フレームあたり）
    int rttMs = -1;               ///< 最後に測った往復時間（まだなら -1）
    uint64_t carUpdatesSent = 0;  ///< 本当に送った座標
    uint64_t carUpdatesDropped = 0; ///< 悪い回線の再現で捨てた座標
    size_t carUpdatesQueued = 0;  ///< 遅れの再現で、まだ出していない座標
    std::string failure;          ///< 失敗した理由（空なら失敗していない）
};

/// @brief bot の本当の位置と向き（自分の画面に描いている、届いた座標から先読みした車と比べるため）
struct BotTruePose
{
    float posX = 0.0f, posY = 0.0f, posZ = 0.0f;
    float yawDeg = 0.0f;
};

/// @brief bot の本当の操作と走り（届いた操作で鳴らした音と比べるため）
struct BotTrueDrive
{
    CarInputState input;       ///< その時刻に使っていた操作
    float forwardSpeed = 0.0f; ///< 車体の向きに沿った速さ（1フレームあたり。ドリフト音を鳴らすかに使う）
    float posX = 0.0f, posZ = 0.0f; ///< 位置
    bool isRacing = false;     ///< 走っているか（GO の前とゴールした後は false。他車の音も、その間は消していく）
};

/// @brief bot の画面に出す HUD の中身（bot の視点のウィンドウで、自分の画面と同じ UI を出すため）
struct BotHudInfo
{
    float raceProgress = 0.0f;   ///< 進行度（周）
    float speed = 0.0f;          ///< 速さ（1フレームあたり。スピードメーターに使う）
    float forwardSpeed = 0.0f;   ///< 車体の向きに沿った速さ（1フレームあたり。速さの演出に使う）
    float maxSpeed = 0.0f;       ///< 最高速（速さの演出を 0〜1 にする）
    bool isRacing = false;       ///< 走っているか（GO の後、ゴールする前）
    bool isFinished = false;     ///< ゴールしたか
    bool isBoosting = false;     ///< ダッシュ中か
    bool isSpinning = false;     ///< スピン中か（カメラが車の向きを追わない）
    std::optional<ItemKind> heldItem; ///< 持っているアイテム
};

class LocalBot
{
public:
    /**
     * @param number 画面に出す番号（1〜）。乱数の種にも使う
     * @param roomId 入る部屋（自分のいる部屋）
     * @param settings 最初の設定
     * @param carParams 車の性能（自分と同じ car_physics.json の値）
     * @param config 接続先（自分と同じ network.json）
     */
    LocalBot(int number, uint8_t roomId, const LocalBotSettings& settings,
        const CarPhysicsParams& carParams, const NetworkConfig& config);

    /**
     * @brief サーバーへ接続して入室を頼む
     * @return 接続できたら true
     */
    bool Start();

    /**
     * @brief 毎フレーム呼ぶ（受信・試合の流れ・物理・送信）
     * @param nowMs 今の時刻（NetworkClock）
     * @param course 走るコース（レースの画面を読み込むまでは nullptr）
     */
    void Update(uint32_t nowMs, const BotCourseLine* course);

    /// @brief 切断する（外した時）
    void Disconnect() { m_connection.Disconnect(); }

    /// @brief 設定を変える（遅れ・揺れ・ロスは、これから送る座標から効く）
    void SetSettings(const LocalBotSettings& settings);

    /// @brief 音の同期の確認で、この bot がすることを決める（走っている間だけ効く。毎フレーム呼んでよい）
    void SetSoundCheckRole(SoundCheckRole role);

    const LocalBotSettings& GetSettings() const { return m_settings; } ///< 今の設定
    int GetNumber() const { return m_number; }                         ///< 画面に出す番号
    uint8_t GetClientId() const { return m_connection.GetMyClientId(); } ///< サーバーが決めた ID（入室前は 0）
    bool HasFailed() const { return m_phase == Phase::Failed; }        ///< 失敗したか
    bool IsInRoom() const;                                             ///< 部屋に入れたか
    LocalBotStatus GetStatus() const;                                  ///< 画面に出す様子
    BotHudInfo GetHudInfo() const;                                     ///< bot の画面に出す HUD の中身

    /**
     * @brief 指定した時刻の、本当の位置と向き（前後のステップの間を混ぜる。自車の描き方と同じ考え）
     * @details bot は同じ PC で動いているので、通信を通らない「正解」が分かる。見比べのデモで使う
     * @param localMs 知りたい時刻（他車を描いた時刻を渡すと、同じ時刻どうしで比べられる）
     * @return スタート位置に並んでから走り終わるまでの間だけ値がある
     */
    std::optional<BotTruePose> GetTruePoseAt(uint32_t localMs) const;

    /**
     * @brief 指定した時刻の、本当の操作と走り
     * @details 通信を通らない「正解」の音を鳴らし、届いた操作で鳴らした音がどれだけ遅れたかを測るのに使う
     * @param localMs 知りたい時刻（他車を描いた時刻を渡すと、画面の車と同じ時刻どうしで比べられる）
     * @return スタート位置に並んでから走り終わるまでの間だけ値がある
     */
    std::optional<BotTrueDrive> GetTrueDriveAt(uint32_t localMs) const;

private:
    /// @brief 1ステップぶんの操作の記録（本当の音を、画面の車と同じ時刻で鳴らすため）
    struct StepRecord
    {
        uint32_t endMs = 0;        ///< そのステップを進め終わった時刻（操作はその前の 1 ステップのあいだ使っていた）
        CarInputState input;
        float forwardSpeed = 0.0f;
    };
    static constexpr size_t STEP_HISTORY_COUNT = 30; ///< 何ステップぶん覚えておくか（画面の車は「今 − 1ステップ」なので、0.5 秒あれば足りる）

    /// @brief 試合の流れのどこにいるか
    enum class Phase
    {
        Connecting, ///< 入室と、部屋に入れたかの返事を待っている
        Lobby,      ///< 部屋で開始を待っている（時計が合ったら準備完了を送る）
        Loading,    ///< レースの画面の読み込みを待っている（自分の画面がコースを渡すまで）
        Countdown,  ///< スタート位置で GO を待っている
        Racing,     ///< 走っている
        Finished,   ///< ゴールした（結果を待ちながら、ゆっくり走り続ける）
        Result,     ///< 結果を見ている（少し待ってからロビーへ戻る）
        Failed,     ///< 失敗した（入れなかった・切れた）
    };

    static constexpr float AFTER_FINISH_SPEED_SCALE = 0.5f; ///< ゴールした後に出す最高速の割合（ゆっくり流す）

    // ---- 時間 ----
    static constexpr uint32_t STEPS_PER_SEC = 60;          ///< 物理の刻み（自分の車と同じ 60Hz）
    static constexpr uint32_t MAX_CATCH_UP_STEPS = 30;     ///< 止まっていた後に一度に進める上限（0.5秒。超えた分は止まっていたことにする）
    static constexpr uint32_t MIN_LOAD_MS = 200;           ///< 読み込みにかかるふりの時間（bot ごとに少し変える）
    static constexpr uint32_t MAX_LOAD_MS = 800;
    static constexpr uint32_t RESULT_VIEW_MS = 2000;       ///< 結果を見てからロビーへ戻るまで
    static constexpr float MAX_TRUE_POSE_AHEAD_MS = 50.0f; ///< 本当の位置を、最後のステップより先へ速度で延ばしてよい上限
    static constexpr uint32_t MIN_ITEM_USE_DELAY_MS = 800;  ///< アイテムを取ってから使うまでの時間（bot ごとに少し変える）
    static constexpr uint32_t MAX_ITEM_USE_DELAY_MS = 2500;
    static constexpr uint32_t DASH_RECHECK_MS = 100;        ///< ダッシュを使うとまずい所（カーブの手前）で待つ時に、次に確かめるまでの時間
    static constexpr uint32_t ITEM_CLAIM_TIMEOUT_MS = 2000; ///< 請求の結果がこれだけ来なければあきらめる（自分の画面の ItemSlot と同じ）
    static constexpr float FAR_CAR_DISTANCE = 1.0e9f;      ///< 送る判断に使う「他車までの距離」（bot は他車を見ないので遠いことにする）

    const int m_number;
    const uint8_t m_roomId;
    LocalBotSettings m_settings;
    const CarPhysicsParams m_carParams;   ///< 公式の性能（入室の時のハッシュと、受け手の先読みの真似に使う）
    CarPhysicsParams m_drivingParams;     ///< 実際に走る性能（ずるをしている時は書き換えた値）
    const NetworkConfig m_config;

    ServerConnection m_connection;        ///< 本物のクライアントと同じ通信
    ReceivedPackets m_received;           ///< 毎回使い回す UDP の受信結果
    LobbyRoom m_room;                     ///< 部屋の人と並び順（自分の画面の MultiplayerManager と同じ部品）
    CarSendScheduler m_sendScheduler;     ///< いつ送るか（自分の車と同じ）
    SenderDeadReckoning m_senderDeadReckoning; ///< 受け手の画面での外れを測る（自分の車と同じ）
    SimulatedLink<PacketCarUpdate> m_link; ///< 送る側の悪い回線
    std::mt19937 m_random;

    Phase m_phase = Phase::Connecting;
    std::string m_failure;
    bool m_hasSentReady = false;
    int m_lastRttMs = -1;
    uint64_t m_carUpdatesSent = 0;
    uint64_t m_carUpdatesDropped = 0;

    // ---- レース ----
    int m_gridIndex = -1;            ///< スタートの並び
    uint32_t m_loadCompleteAtMs = 0; ///< 読み込みが終わったことにする時刻
    bool m_hasSentLoadComplete = false; ///< 読み込みの完了を伝えたか
    bool m_isPlacedOnGrid = false;   ///< スタート位置に置いたか
    bool m_hasGoTime = false;
    uint32_t m_goLocalMs = 0;        ///< GO のローカル時刻
    uint32_t m_stepIndex = 0;        ///< GO から進めた物理のステップ数
    uint32_t m_stateTimeMs = 0;      ///< 今の状態を計算した時刻
    uint32_t m_resultAtMs = 0;       ///< 結果が届いた時刻

    CarPhysicsState m_car;           ///< 車の状態（自分の車と同じ形）
    CarPhysicsState m_prevCar;       ///< 1つ前のステップの状態（本当の位置を、ステップの間の時刻で求めるため）
    float m_posY = 0.0f;             ///< 高さ（スタート位置の高さのまま）
    bool m_isOnRoad = true;          ///< 最後のステップを道の上として進めたか（送る状態に載せる）
    CarInputState m_input;           ///< 最後に使った操作（送る判断と、受け手の先読みに使う）
    std::deque<StepRecord> m_stepHistory; ///< 直近のステップの操作（古い順）
    BotDriver m_driver;              ///< 運転（操作と進行度を決める）
    SoundCheckDriver m_soundCheckDriver; ///< 音の同期を確かめる時の運転
    SoundCheckRole m_soundCheckRole = SoundCheckRole::None;
    float m_raceProgress = 0.0f;     ///< 進行度（周）

    // ---- アイテム（自分の画面の車と同じ決まりで、箱を取って使い、オイルを踏んだら滑る） ----
    std::optional<uint8_t> m_claimedBox;     ///< 結果を待っている箱
    uint32_t m_claimSentMs = 0;              ///< 請求を送った時刻（結果が来なければあきらめる）
    std::optional<ItemKind> m_heldItem;      ///< 持っているアイテム
    uint32_t m_useItemAtMs = 0;              ///< 持っているアイテムを使う時刻（取ってから少し待つ）
    std::optional<uint32_t> m_boostEndMs;    ///< ダッシュが終わる時刻
    std::optional<uint32_t> m_spinEndMs;     ///< スピンが終わる時刻
    OilSpots m_oils;                         ///< この bot の画面にあるオイル（踏んだかは bot の画面で決める）
    uint8_t m_oilPlaceSeq = 0;               ///< 置いたオイルに付ける番号

    // ---- 受信 ----
    void ReceiveTcp(uint32_t nowMs);
    void HandleTcpPacket(const std::vector<char>& packet, uint32_t nowMs);
    void ReceiveUdp(uint32_t nowMs);

    // ---- 試合の流れ ----
    void UpdateLobby();
    void UpdateLoading(uint32_t nowMs, const BotCourseLine* course);
    void UpdateRace(uint32_t nowMs, const BotCourseLine& course);
    void UpdateResult(uint32_t nowMs);
    void PlaceOnGrid(const BotCourseLine& course);
    void OnRaceStarted(uint32_t nowMs);

    // ---- 車 ----
    uint32_t StepEndMs(uint32_t stepIndex) const;              ///< ステップを進め終わった時刻
    void StepCar(const BotCourseLine& course, uint32_t stepIndex); ///< 物理を1ステップ進める
    void ResetItems();                                         ///< 持ち物とオイルを消す（レースの始め）
    void TryClaimBox(float progressBefore, uint32_t stepIndex); ///< 真ん中の列の箱を通り過ぎたら、触ったとして請求する
    void CheckOilHit(uint32_t stepIndex);                       ///< オイルを踏んだら滑り、サーバーに知らせる
    void UseItemIfDue(uint32_t nowMs, const BotCourseLine& course); ///< 使う時刻が来たら、持っているアイテムを使う（ダッシュは、道から出ずに走り切れる時だけ）
    float CurrentSpeedScale() const;                            ///< 出していい最高速の割合（ゴールした後はゆっくり流す）
    void OnItemResult(const PacketItemResult& result, uint32_t nowMs); ///< 請求の結果（取れたら持つ）

    // ---- 送信 ----
    void SendCarIfDue(uint32_t nowMs);
    PacketCarUpdate BuildCarUpdate() const;

    void Fail(const std::string& reason);
};
