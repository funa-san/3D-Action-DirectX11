/**
 * @file NetworkPacket.h
 * @brief クライアントとサーバーで共有するパケット定義（この1ファイルだけが正）
 * @details 両方のプロジェクトが Shared フォルダのこのファイルを読む。サーバー専用の値はサーバーの Packet.h に置く
 */
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <cstddef>
#include <type_traits>
#include "RaceRules.h"

 /// @brief 通信仕様のバージョン（パケット定義を変えたら上げる）
constexpr uint8_t PROTOCOL_VERSION = 10;

/// @brief トークンがまだ無いことを表す値（サーバーは 0 を発行しない）
constexpr uint32_t NO_SESSION_TOKEN = 0;

/// @brief リザルトに載せる最大人数（部屋の定員と同じ）
constexpr int MAX_RESULT_ENTRIES = 4;

/// @brief 未完走を表すゴールタイム
constexpr uint32_t DNF_TIME_MS = 0xFFFFFFFF;

/// @brief 操作量（-1〜1）を1バイトで送るときの目盛りの数
constexpr float INPUT_AXIS_SCALE = 127.0f;

/// @brief パケットの種類
enum class PacketType : uint8_t
{
    Join = 0,          ///< 入室要求 (TCP)
    Leave = 1,         ///< 退出・切断の通知 (TCP)
    CarUpdate = 2,     ///< 車の状態 (UDP)
    // 3 は廃止した HitEvent。古いビルドと混ざっても誤読しないよう番号は再利用しない
    Ready = 4,         ///< 準備完了・開始 (TCP)
    Ping = 5,          ///< RTT計測・時計合わせ (UDP)
    JoinAccepted = 6,  ///< 入室許可 (TCP)
    JoinRejected = 7,  ///< 入室拒否 (TCP)
    Heartbeat = 8,     ///< 生存確認 (TCP)
    LobbyReturn = 9,   ///< ロビーに戻った (TCP)
    LoadComplete = 10, ///< レース画面の読み込み完了 (TCP)
    Countdown = 11,    ///< GOのサーバー時刻の通知 (TCP)
    FinishReport = 12, ///< ゴールタイムの報告 (TCP)
    RaceResult = 13,   ///< 確定した着順 (TCP)
};

/// @brief 入室を断った理由
enum class JoinRejectReason : uint8_t
{
    RoomFull = 0,            ///< 満員
    RaceInProgress = 1,      ///< レース中
    VersionMismatch = 2,     ///< バージョン違い
    CarSettingsMismatch = 3, ///< 車の性能（car_physics.json）が部屋の基準と違う
};

/// @brief Readyパケットの状態
enum class ReadyState : uint8_t
{
    NotReady = 0,  ///< 準備中
    Ready = 1,     ///< 準備完了
    StartGame = 2, ///< 開始要求 / 開始通知
};

#pragma pack(push, 1)

/// @brief 全パケット共通のヘッダー
struct PacketHeader
{
    PacketType type;     ///< 種類
    uint8_t clientId;    ///< 送信者のID
    uint16_t packetSize; ///< パケット全体のサイズ
};

/// @brief 車の状態フラグ（1バイト）
struct CarStateFlags
{
    uint8_t isBraking : 1;
    uint8_t isHandbrake : 1;
    uint8_t isOnRoad : 1;
    uint8_t isFinished : 1;
    uint8_t reserved : 4;
};

/**
 * @brief 入室要求
 * @details
 * 他車は「相手も自分と同じ物理の式・同じ車の性能で走る」前提でデッドレコニングする。
 * その前提を入室の時に確かめるため、車の性能から作ったハッシュも送る
 */
struct PacketJoin
{
    PacketHeader header;
    uint8_t protocolVersion; ///< 通信仕様のバージョン
    uint32_t carParamsHash;  ///< 車の性能（car_physics.json の値）から作ったハッシュ。部屋の基準と違えば入れない
};

/// @brief 入室拒否
struct PacketJoinRejected
{
    PacketHeader header;
    JoinRejectReason reason; ///< 理由
};

/// @brief 入室許可（TCPで本人にだけ送る）
struct PacketJoinAccepted
{
    PacketHeader header;   ///< clientId が決まったID
    uint32_t sessionToken; ///< 以後のUDPに載せるトークン（UDPで本人だと示すのに使う）
};

/// @brief 準備状態・開始
struct PacketReady
{
    PacketHeader header;
    ReadyState state; ///< 状態
};

/// @brief RTT計測と時計合わせ
struct PacketPing
{
    PacketHeader header;
    uint32_t sessionToken; ///< 入室時のトークン（UDPのパケットはすべてヘッダーの直後に置く）
    uint32_t clientTimeMs; ///< クライアントの送信時刻（そのまま返ってくる）
    uint32_t serverTimeMs; ///< サーバーの受信時刻（サーバーが書き込む）
};

/// @brief GOの時刻の通知
struct PacketCountdown
{
    PacketHeader header;
    uint32_t serverTimeMs;   ///< 送信時のサーバー時刻
    uint32_t goServerTimeMs; ///< GOになるサーバー時刻
};

/// @brief ゴールタイムの報告
struct PacketFinishReport
{
    PacketHeader header;
    uint32_t raceTimeMs; ///< GOからゴールラインを越えるまでの時間
};

/// @brief リザルトの1人分
struct RaceResultEntry
{
    uint8_t clientId;      ///< プレイヤーのID
    uint32_t finishTimeMs; ///< ゴールタイム（未完走は DNF_TIME_MS）
};

/// @brief 確定した着順（1位から順に並ぶ）
struct PacketRaceResult
{
    PacketHeader header;
    uint8_t entryCount;                          ///< 載っている人数
    RaceResultEntry entries[MAX_RESULT_ENTRIES]; ///< 着順
};

/**
 * @brief 車の状態と、その時の操作
 * @details 物理の状態（位置・向き・速度）と操作がそろうと、受け手は同じ物理で先読みできる
 */
struct PacketCarUpdate
{
    PacketHeader header;
    uint32_t sessionToken; ///< 入室時のトークン（サーバーが確かめ、消してから中継する）
    uint32_t sequence;     ///< 連番（順序逆転の検出用）
    uint32_t sendTimeMs;   ///< この状態を計算した時刻（サーバー時計）

    float posX, posY, posZ;
    float rotX, rotY, rotZ;
    float velX, velZ;      ///< 速度（1/60秒あたり）

    int8_t accelInput;     ///< アクセル操作（EncodeInputAxis で1バイトにした値。-1 で前進）
    int8_t turnInput;      ///< ハンドル操作（同じく1バイト。+1 で左）
    CarStateFlags flags;   ///< サイドブレーキなど

    float raceProgress;    ///< スタートからの進行度（周回数単位。RACE_LAP_COUNT に届いたらゴール）
};

#pragma pack(pop)

/// @brief UDPのパケットでトークンが置かれている位置（サーバーは種類に関係なくここを読む）
constexpr size_t UDP_SESSION_TOKEN_OFFSET = sizeof(PacketHeader);

static_assert(sizeof(PacketHeader) == 4, "PacketHeader size mismatch.");
static_assert(sizeof(CarStateFlags) == 1, "CarStateFlags size mismatch.");
static_assert(sizeof(PacketJoin) == 9, "PacketJoin size mismatch.");
static_assert(sizeof(PacketJoinRejected) == 5, "PacketJoinRejected size mismatch.");
static_assert(sizeof(PacketJoinAccepted) == 8, "PacketJoinAccepted size mismatch.");
static_assert(sizeof(PacketReady) == 5, "PacketReady size mismatch.");
static_assert(sizeof(PacketPing) == 16, "PacketPing size mismatch.");
static_assert(sizeof(PacketCountdown) == 12, "PacketCountdown size mismatch.");
static_assert(sizeof(PacketFinishReport) == 8, "PacketFinishReport size mismatch.");
static_assert(sizeof(RaceResultEntry) == 5, "RaceResultEntry size mismatch.");
static_assert(sizeof(PacketRaceResult) == 25, "PacketRaceResult size mismatch.");
static_assert(sizeof(PacketCarUpdate) == 55, "PacketCarUpdate size mismatch.");

// UDPのパケットはすべてヘッダーの直後にトークンを置く（ずれたらビルドで気づけるようにする）
static_assert(offsetof(PacketPing, sessionToken) == UDP_SESSION_TOKEN_OFFSET, "PacketPing token offset mismatch.");
static_assert(offsetof(PacketCarUpdate, sessionToken) == UDP_SESSION_TOKEN_OFFSET, "PacketCarUpdate token offset mismatch.");

/**
 * @brief 操作量（-1〜1）を1バイトにする
 * @param value 操作量
 * @return -127〜127（キーボードの -1 / 0 / 1 は、戻すと同じ値になる）
 */
inline int8_t EncodeInputAxis(float value)
{
    const float clamped = std::clamp(value, -1.0f, 1.0f);
    return static_cast<int8_t>(std::lround(clamped * INPUT_AXIS_SCALE));
}

/**
 * @brief 1バイトの操作量を -1〜1 に戻す
 * @param value 受け取った値（-128 は -1 として扱う）
 * @return 操作量
 */
inline float DecodeInputAxis(int8_t value)
{
    return std::clamp(static_cast<float>(value) / INPUT_AXIS_SCALE, -1.0f, 1.0f);
}

/**
 * @brief 種類とIDからヘッダーを作る
 * @tparam T パケットの型（サイズに使う）
 */
template <typename T>
constexpr PacketHeader MakeHeader(PacketType type, uint8_t clientId)
{
    return { type, clientId, static_cast<uint16_t>(sizeof(T)) };
}

/**
 * @brief 長さを確かめてから受信データをパケットとして読む
 * @return サイズが足りて読めたら true
 */
template <typename T>
bool TryParsePacket(const char* data, size_t size, T& out)
{
    static_assert(std::is_trivially_copyable_v<T>, "Only trivially copyable types can be parsed.");

    if (data == nullptr || size < sizeof(T)) return false;

    std::memcpy(&out, data, sizeof(T));
    return true;
}