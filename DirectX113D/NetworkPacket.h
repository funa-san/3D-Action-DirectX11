/**
 * @file NetworkPacket.h
 * @brief ネットワーク通信で使用されるパケットの構造体定義
 * @details
 * 通信帯域を節約するため、ビットフィールドを活用し、
 * #pragma pack(push, 1) によってパディング（コンパイラによる隙間）を無効化しています。
 */
#pragma once
#include <cstdint>
#include <cstring>
#include <type_traits>

/**
 * @brief パケットの種類を定義する列挙型
 */
enum class PacketType : uint8_t
{
    Join = 0,         ///< 新規接続要求 (TCP)
    Leave = 1,        ///< 接続切断通知 (TCP)
    CarUpdate = 2,    ///< 車両の座標・状態更新データ (UDP)
    HitEvent = 3,     ///< 衝突イベント通知 (UDP)
    Ready = 4,        ///< 準備完了・ゲーム開始通知 (TCP)
    Ping = 5,         ///< レイテンシ計測用のエコーパケット (UDP)
    JoinAccepted = 6  ///< サーバーが確定させた自分のIDの通知（本人にのみ送る）
};

// 構造体のパディングを無効化し、メモリサイズを厳密に保つ
#pragma pack(push, 1) 

/**
 * @brief 車両の状態フラグを1バイトに圧縮管理する構造体
 */
struct CarStateFlags
{
    uint8_t isBraking : 1;  ///< ブレーキ状態（1:ON / 0:OFF）
    uint8_t isDrifting : 1; ///< ドリフト状態
    uint8_t isOnRoad : 1;   ///< ダート判定用
    uint8_t isFinished : 1; ///< 完走状態
    uint8_t lap : 3;        ///< 現在の周回数
    uint8_t reserved : 1;   ///< 将来の拡張用予約領域
};

/**
 * @brief すべての通信パケットの先頭に付与される共通ヘッダー
 */
struct PacketHeader
{
    PacketType type;      ///< パケットの種類
    uint8_t clientId;     ///< 送信者のクライアントID 
    uint16_t packetSize;  ///< このパケットの総サイズ 
};

/**
 * @brief ゲーム中の車両情報を送受信するためのメインパケット構造体（UDP）
 */
struct PacketCarUpdate
{
    PacketHeader header;
    uint32_t sequence;      ///< パケットの連番（順序逆転・ロス検出用）

    float posX, posY, posZ;
    float rotX, rotY, rotZ;

    float velX, velY, velZ; ///< デッドレコニング(予測移動)用の速度ベクトル

    float steerAngle;
    CarStateFlags flags;

	float finishTime; ///< ゴールタイム（完走時のみ有効、未完走は -1.0f)
};

/**
 * @brief 衝突（ヒット）イベントとノックバック量を通知するパケット（UDP）
 */
struct PacketHitEvent
{
    PacketHeader header;
    uint8_t targetId;     ///< ノックバックを受ける対象のクライアントID 
    float knockbackX;
    float knockbackZ;
};

/**
 * @brief マッチング時の準備完了・ゲーム開始を通知するパケット（TCP）
 * @details
 * 帯域節約のため、1つのパケットで「待機」「準備完了」「ゲーム開始」の3状態を表現します。
 */
struct PacketReady
{
    PacketHeader header;
    uint8_t isStart;      ///< 0: 準備未完了(Not Ready), 1: 準備完了(Ready), 2: ゲーム開始(Start)
};

#pragma pack(pop)

// サーバー側の Packet.h と同じサイズであることをコンパイル時に保証する
static_assert(sizeof(PacketHeader) == 4, "PacketHeader must be 4 bytes.");
static_assert(sizeof(CarStateFlags) == 1, "CarStateFlags must be packed into 1 byte.");
static_assert(sizeof(PacketCarUpdate) == 53, "PacketCarUpdate must match the server definition.");
static_assert(sizeof(PacketHitEvent) == 13, "PacketHitEvent must match the server definition.");
static_assert(sizeof(PacketReady) == 5, "PacketReady must match the server definition.");

/**
 * @brief 受信バイト列を安全にパケット構造体へ変換する
 * @details
 * UDP/TCPで届くバイト列は外部からの信頼できない入力です。
 * 長さを検証せずにreinterpret_castすると未初期化領域を読むことになるため、
 * 必ずサイズ確認 → memcpyの順で変換します。
 * memcpyを経由することで、char配列を構造体として直接解釈する際の
 * アライメント違反も同時に回避できます。
 * @tparam T   変換先のパケット構造体
 * @param data 受信バッファの先頭
 * @param size 実際に受信したバイト数
 * @param out  変換結果の格納先
 * @return     変換に成功したら true / 長さが足りなければ false
 */
template <typename T>
bool TryParsePacket(const char* data, size_t size, T& out)
{
    static_assert(std::is_trivially_copyable<T>::value,
        "Only trivially copyable types can be parsed from a network buffer.");

    if (data == nullptr || size < sizeof(T)) return false;

    std::memcpy(&out, data, sizeof(T));
    return true;
}


