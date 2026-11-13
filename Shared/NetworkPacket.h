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
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>
#include "RaceRules.h"

 /// @brief 通信仕様のバージョン（パケット定義を変えたら上げる）
constexpr uint8_t PROTOCOL_VERSION = 16;

/// @brief トークンがまだ無いことを表す値（サーバーは 0 を発行しない）
constexpr uint32_t NO_SESSION_TOKEN = 0;

/// @brief リザルトに載せる最大人数（部屋の定員と同じ）
constexpr int MAX_RESULT_ENTRIES = 4;

/// @brief サーバーにある部屋の数（決まった数だけ用意し、作ったり消したりしない）
constexpr int ROOM_COUNT = 4;

/// @brief 部屋を指定しない（入る時は「おまかせ」、セッションでは「まだどの部屋にもいない」）
constexpr uint8_t NO_ROOM = 0xFF;

/// @brief 未完走を表すゴールタイム
constexpr uint32_t DNF_TIME_MS = 0xFFFFFFFF;

/// @brief アイテムの請求に「誰も取っていない」と返すときの ID（受け付けなかった請求の本人にだけ送る。仮に取った表示を取り消すだけで、箱の状態は変えない）
constexpr uint8_t NO_ITEM_WINNER = 0xFF;

/// @brief 操作量（-1〜1）を1バイトで送るときの目盛りの数
constexpr float INPUT_AXIS_SCALE = 127.0f;

// ---- 車の状態を 16bit の整数で送るときの、1目盛りの大きさ（量子化） ----
// float（4バイト）のままだと 1台の状態が 55バイトになる。範囲と必要な細かさを決めて 2バイトに詰め、37バイトにする

/// @brief 水平の位置（x, z）。±32767 まで送れる（コースは x が約 -11000〜14000、z が約 -14500〜0）。1目盛りは車の長さ（280）の約1/280
constexpr float CAR_POSITION_STEP = 1.0f;

/// @brief 高さ（y）。±4096 まで送れる
constexpr float CAR_HEIGHT_STEP = 1.0f / 8.0f;

/// @brief 向き（度）。-180〜180 を 65536 目盛りに分ける（1目盛りは約 0.0055 度）
constexpr float CAR_ANGLE_STEP = 180.0f / 32768.0f;

/// @brief 速度（1/60秒あたり）。±1024 まで送れる（最高速 57.5、ダッシュで ×1.3。偽の速度もサーバーが「ありえない」と分かる大きさまで届く）
constexpr float CAR_VELOCITY_STEP = 1.0f / 32.0f;

/// @brief 進行度（周回数）。±4周まで送れる（1目盛りは1周の 1/8192 ＝ 約 8 の距離）
constexpr float RACE_PROGRESS_STEP = 1.0f / 8192.0f;

// 4周以上にするなら、RACE_PROGRESS_STEP の目盛りを広げる
static_assert(RACE_LAP_COUNT < 4, "RACE_PROGRESS_STEP cannot carry 4 or more laps.");

/// @brief サーバーのログ1行に載せる文字数の上限（バイト。長い行は切る）
constexpr size_t MAX_SERVER_LOG_TEXT = 240;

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
    ItemClaim = 14,    ///< アイテムの箱に触った (TCP)
    ItemResult = 15,   ///< アイテムの箱を誰が取ったか (TCP)
    // 16 は廃止した ServerEcho（サーバーが見ている自車）。3 と同じく番号は再利用しない
    ServerLog = 17,    ///< サーバーのコンソールのログ1行（ヘッダーの後ろに文字列が続く。長さは可変） (TCP)
    RoomList = 18,          ///< 部屋の一覧（人数と状態。変わるたびに、サーバーに入っている全員へ） (TCP)
    RoomEnter = 19,         ///< この部屋に入りたい (TCP)
    RoomEntered = 20,       ///< 部屋に入った（本人にだけ。部屋の人の Join と Ready の後に届く） (TCP)
    RoomEnterRejected = 21, ///< 部屋に入れなかった（サーバーからは切断しない） (TCP)
    RoomLeave = 22,         ///< 部屋を出て一覧に戻る (TCP)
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
    uint8_t isBoosting : 1; ///< ダッシュ中（受け手のデッドレコニングも、同じ倍率で先を予想する）
    uint8_t reserved : 3;
};

/**
 * @brief サーバーへの入室要求（ID とトークンをもらう。部屋にはまだ入らない）
 * @details
 * 他車は「相手も自分と同じ物理の式・同じ車の性能で走る」前提でデッドレコニングする。
 * その前提を確かめるため、車の性能から作ったハッシュも送る。公式の値とはここで、部屋の基準とは部屋に入る時に比べる
 */
struct PacketJoin
{
    PacketHeader header;
    uint8_t protocolVersion; ///< 通信仕様のバージョン
    uint32_t carParamsHash;  ///< 車の性能（car_physics.json の値）から作ったハッシュ。部屋の基準と違えば入れない
};

/// @brief 部屋の一覧の1部屋分
struct RoomListEntry
{
    uint8_t memberCount; ///< 入っている人数
    uint8_t isRacing;    ///< レース中か（1 ならレース中で入れない）
};

/// @brief 部屋の一覧（ROOM_COUNT 部屋分。番号は添字）
struct PacketRoomList
{
    PacketHeader header;
    RoomListEntry rooms[ROOM_COUNT];
};

/// @brief この部屋に入りたい
struct PacketRoomEnter
{
    PacketHeader header;
    uint8_t roomId; ///< 部屋の番号（NO_ROOM ならおまかせ：ロビー中で空きのある、一番人の多い部屋）
};

/// @brief 部屋に入った（本人にだけ送る）
struct PacketRoomEntered
{
    PacketHeader header; ///< clientId は本人
    uint8_t roomId;      ///< 入った部屋の番号（おまかせの時は、サーバーが選んだ部屋）
};

/// @brief 部屋に入れなかった
struct PacketRoomEnterRejected
{
    PacketHeader header;
    uint8_t roomId;          ///< 入ろうとした部屋（おまかせで入れる部屋が無ければ NO_ROOM）
    JoinRejectReason reason; ///< 理由（満員・レース中・車の性能の違い）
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
 * @brief アイテムの箱に触った（サーバーに取ったことを認めてもらう）
 * @details
 * 届いた順ではなく、ここに入れた「触った時刻」でサーバーが決める。
 * 一度きりで必ず届いてほしく、時刻はパケットの中にあるので届くのが遅れても公平さは変わらない（確定が遅れるだけ）。なので TCP で送る
 */
struct PacketItemClaim
{
    PacketHeader header;
    uint8_t boxId;          ///< 箱の番号（ItemRules.h の ITEM_BOXES の添字）
    uint32_t touchServerMs; ///< 触った時刻（サーバー時計。物理のステップの中で、触れた瞬間まで補間した値）
};

/**
 * @brief 箱を誰が取ったか（全員に配る。受け付けなかった請求には、本人にだけ「誰も取っていない」を送る）
 * @details 箱が戻る時刻もサーバー時刻で送るので、全員の画面で同じ時刻に戻る（GO と同じ考え方）
 */
struct PacketItemResult
{
    PacketHeader header;
    uint8_t boxId;                ///< 箱の番号
    uint8_t winnerId;             ///< 取った人（NO_ITEM_WINNER なら誰も取っていない）
    uint8_t firstArrivedId;       ///< 届いた順なら取っていた人（winnerId と違えば、触った時刻で決めたことで結果が変わった）
    uint32_t winnerTouchServerMs; ///< 取った人が触った時刻（サーバー時計）
    uint32_t respawnServerMs;     ///< 箱が戻る時刻（サーバー時計）
};

/**
 * @brief 車の位置・向き・速度・進行度を 16bit の整数にしたもの（18バイト）
 * @details 中身は直接読み書きせず、QuantizeCarState で作り DequantizeCarState で戻す（目盛りは上の CAR_*_STEP）
 */
struct QuantizedCarState
{
    int16_t posX, posY, posZ;
    int16_t rotX, rotY, rotZ;
    int16_t velX, velZ;
    int16_t raceProgress;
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

    QuantizedCarState state; ///< 位置・向き・速度・進行度（量子化した値）

    int8_t accelInput;     ///< アクセル操作（EncodeInputAxis で1バイトにした値。-1 で前進）
    int8_t turnInput;      ///< ハンドル操作（同じく1バイト。+1 で左）
    CarStateFlags flags;   ///< サイドブレーキなど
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
static_assert(sizeof(QuantizedCarState) == 18, "QuantizedCarState size mismatch.");
static_assert(sizeof(PacketCarUpdate) == 37, "PacketCarUpdate size mismatch.");
static_assert(sizeof(PacketItemClaim) == 9, "PacketItemClaim size mismatch.");
static_assert(sizeof(PacketItemResult) == 15, "PacketItemResult size mismatch.");
static_assert(sizeof(RoomListEntry) == 2, "RoomListEntry size mismatch.");
static_assert(sizeof(PacketRoomList) == 4 + 2 * ROOM_COUNT, "PacketRoomList size mismatch.");
static_assert(sizeof(PacketRoomEnter) == 5, "PacketRoomEnter size mismatch.");
static_assert(sizeof(PacketRoomEntered) == 5, "PacketRoomEntered size mismatch.");
static_assert(sizeof(PacketRoomEnterRejected) == 6, "PacketRoomEnterRejected size mismatch.");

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
 * @brief 値を目盛りの数（16bit）にする。一番近い目盛りに丸め、範囲の外は端に寄せる
 * @details NaN・無限大は 0 にする（整数には NaN が無いので、壊れた値はパケットに乗らない）
 * @param value 送る値
 * @param step 1目盛りの大きさ
 */
inline int16_t QuantizeToInt16(float value, float step)
{
    if (!std::isfinite(value)) return 0;
    const float steps = std::clamp(value / step, -32767.0f, 32767.0f);
    return static_cast<int16_t>(std::lround(steps));
}

/// @brief 目盛りの数を値に戻す
inline float DequantizeFromInt16(int16_t steps, float step)
{
    return static_cast<float>(steps) * step;
}

/**
 * @brief 角度（度）を 16bit にする
 * @details 自車の向きは折り返さない連続した値（720度なども）なので、-180〜180 に畳んでから丸める。受け手は最短の差で補間するので、畳んでも回り込まない
 * @param degrees 角度（度）
 */
inline int16_t QuantizeAngleDeg(float degrees)
{
    if (!std::isfinite(degrees)) return 0;

    float wrapped = std::fmod(degrees, 360.0f); // -360〜360
    if (wrapped >= 180.0f) wrapped -= 360.0f;
    else if (wrapped < -180.0f) wrapped += 360.0f;

    long steps = std::lround(wrapped / CAR_ANGLE_STEP); // -32768〜32768
    if (steps > 32767) steps -= 65536;                  // 180度は -180度と同じ向き
    return static_cast<int16_t>(steps);
}

/// @brief 16bit の角度を度（-180〜180）に戻す
inline float DequantizeAngleDeg(int16_t steps)
{
    return static_cast<float>(steps) * CAR_ANGLE_STEP;
}

/**
 * @brief 進行度を 16bit にする
 * @details 切り捨てで丸める。四捨五入だとゴールの手前（2.99995周など）を 3周と送り、サーバーが一瞬早く完走と認めてしまう
 * @param laps スタートからの進行度（周回数）
 */
inline int16_t QuantizeRaceProgress(float laps)
{
    if (!std::isfinite(laps)) return 0;
    const float steps = std::clamp(std::floor(laps / RACE_PROGRESS_STEP), -32768.0f, 32767.0f);
    return static_cast<int16_t>(steps);
}

/// @brief 16bit の進行度を周回数に戻す
inline float DequantizeRaceProgress(int16_t steps)
{
    return static_cast<float>(steps) * RACE_PROGRESS_STEP;
}

/// @brief 量子化する前の車の状態（送り手が詰める値・受け手が戻した値）
struct CarStateValues
{
    float posX = 0.0f, posY = 0.0f, posZ = 0.0f;
    float rotX = 0.0f, rotY = 0.0f, rotZ = 0.0f; ///< 度
    float velX = 0.0f, velZ = 0.0f;              ///< 1/60秒あたり
    float raceProgress = 0.0f;                   ///< 周回数
};

/// @brief 車の状態をパケットに載せる形にする
inline QuantizedCarState QuantizeCarState(const CarStateValues& values)
{
    QuantizedCarState q;
    q.posX = QuantizeToInt16(values.posX, CAR_POSITION_STEP);
    q.posY = QuantizeToInt16(values.posY, CAR_HEIGHT_STEP);
    q.posZ = QuantizeToInt16(values.posZ, CAR_POSITION_STEP);
    q.rotX = QuantizeAngleDeg(values.rotX);
    q.rotY = QuantizeAngleDeg(values.rotY);
    q.rotZ = QuantizeAngleDeg(values.rotZ);
    q.velX = QuantizeToInt16(values.velX, CAR_VELOCITY_STEP);
    q.velZ = QuantizeToInt16(values.velZ, CAR_VELOCITY_STEP);
    q.raceProgress = QuantizeRaceProgress(values.raceProgress);
    return q;
}

/// @brief パケットの車の状態を値に戻す（どんなバイト列からでも、有限の値しか出てこない）
inline CarStateValues DequantizeCarState(const QuantizedCarState& q)
{
    CarStateValues values;
    values.posX = DequantizeFromInt16(q.posX, CAR_POSITION_STEP);
    values.posY = DequantizeFromInt16(q.posY, CAR_HEIGHT_STEP);
    values.posZ = DequantizeFromInt16(q.posZ, CAR_POSITION_STEP);
    values.rotX = DequantizeAngleDeg(q.rotX);
    values.rotY = DequantizeAngleDeg(q.rotY);
    values.rotZ = DequantizeAngleDeg(q.rotZ);
    values.velX = DequantizeFromInt16(q.velX, CAR_VELOCITY_STEP);
    values.velZ = DequantizeFromInt16(q.velZ, CAR_VELOCITY_STEP);
    values.raceProgress = DequantizeRaceProgress(q.raceProgress);
    return values;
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

/**
 * @brief サーバーのログ1行をパケットにする（ヘッダーの後ろに文字列をそのまま続ける。終わりの 0 は付けない）
 * @details
 * ログの長さは行ごとに違うので、決まった大きさの構造体にせず、ヘッダーの packetSize で長さを伝える（TCP は packetSize で区切っている）。
 * MAX_SERVER_LOG_TEXT より長い行は切る。UTF-8 の文字の途中で切らないよう、続きのバイト（10xxxxxx）の前まで戻す
 * @param text ログ1行（改行は含めない）
 * @return 送るバイト列
 */
inline std::vector<char> BuildServerLogPacket(std::string_view text)
{
    size_t length = (std::min)(text.size(), MAX_SERVER_LOG_TEXT);
    while (length < text.size() && length > 0 && (static_cast<unsigned char>(text[length]) & 0xC0) == 0x80)
    {
        --length;
    }

    const PacketHeader header = { PacketType::ServerLog, 0, static_cast<uint16_t>(sizeof(PacketHeader) + length) };
    std::vector<char> packet(sizeof(PacketHeader) + length);
    std::memcpy(packet.data(), &header, sizeof(PacketHeader));
    if (length > 0) std::memcpy(packet.data() + sizeof(PacketHeader), text.data(), length);
    return packet;
}

/**
 * @brief 届いたサーバーのログのパケットから、文字列を取り出す
 * @details 長さが合わない・長すぎるものは読まない。制御文字は表示が崩れないよう ? にする
 * @param data 届いたパケット
 * @param size その大きさ
 * @return ログ1行（読めなければ nullopt）
 */
inline std::optional<std::string> ParseServerLogPacket(const char* data, size_t size)
{
    PacketHeader header;
    if (!TryParsePacket(data, size, header)) return std::nullopt;
    if (header.type != PacketType::ServerLog || header.packetSize != size) return std::nullopt;

    const size_t length = size - sizeof(PacketHeader);
    if (length > MAX_SERVER_LOG_TEXT) return std::nullopt;

    std::string text(data + sizeof(PacketHeader), length);
    for (char& ch : text)
    {
        const unsigned char code = static_cast<unsigned char>(ch);
        if (code < 0x20 || code == 0x7F) ch = '?';
    }
    return text;
}