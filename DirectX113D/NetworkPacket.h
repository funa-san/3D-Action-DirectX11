#pragma once
#include <cstdint>

/**
 * @brief パケットの種類を定義する列挙型
 *
 * UDP通信で送受信されるパケットがどのようなデータを含んでいるかを識別します。
 */
enum class PacketType : uint8_t
{
    // === TCP用（ロビー・確実な状態遷移） ===
    Join = 0,       // 新規接続要求
    Leave = 1,      // 接続切断通知
    Ready = 4,      // 準備完了・ゲーム開始通知

    // === UDP用（インゲーム・リアルタイム同期） ===
    CarUpdate = 2,  // 車両の座標・状態更新データ
    HitEvent = 3    // 衝突イベント通知
};

/**
 * @brief 車両の状態フラグを管理する構造体
 *
 * 1バイト（8ビット）の容量に各状態をビットフィールドとして詰め込み、通信量を最小化します。
 */
struct CarStateFlags
{
    uint8_t isBraking : 1; // ブレーキを踏んでいるか（1:ON / 0:OFF）
    uint8_t isDrifting : 1; // ドリフト中か（タイヤ跡や土煙の描画判定用）
    uint8_t isOnRoad : 1; // 道の上にいるか（ダート判定用）
    uint8_t reserved : 5; // 将来の機能拡張用の予約領域（残り5ビット）
};

// 構造体のパディング（隙間）を無効化し、メモリサイズを厳密に保つ
#pragma pack(push, 1) 

/**
 * @brief すべての通信パケットの先頭に付与される共通ヘッダー
 * @details
 * パケットの種類、送信者ID、および総サイズを管理します。
 * TCP通信におけるストリームデータのフレーミング（切り出し）処理に packetSize が必須となります。
 */
struct PacketHeader
{
    PacketType type;      // パケットの種類 (1 byte)
    uint8_t clientId;     // 送信者のクライアントID (1 byte)
    uint16_t packetSize;  // このパケットの総サイズ (2 bytes)
};

/**
 * @brief ゲーム中の車両情報を送受信するためのメインパケット構造体
 *
 * UDP通信を使用して毎フレーム送信されます。パケットロスや順序逆転を考慮し、
 * シーケンス番号（sequence）と予測補間用の速度（vel）を含みます。
 *
 * @note #pragma pack(push, 1) によりパディングが無効化されているため、
 * この構造体のサイズは正確に47バイトになります。
 */
struct PacketCarUpdate
{
    PacketHeader header;    // 共通ヘッダー
    uint32_t sequence;      // パケットの連番（順序逆転・ロス検出用）

    // --- 車のトランスフォーム ---
    float posX, posY, posZ; // ワールド空間における車両のX, Y, Z座標
    float rotX, rotY, rotZ; // 車両の回転角度（Pitch, Yaw, Roll）

    // --- 速度（デッドレコニング用） ---
    float velX, velY, velZ; // 車両の移動速度ベクトル（パケット欠落時の予測移動に使用）

    // --- 見た目・演出用 ---
    float steerAngle;       // タイヤのステアリング切れ角（他プレイヤーからの見た目反映用）
    CarStateFlags flags;    // 各種アクションの状態フラグ
};

/**
 * @brief 他車との衝突（ヒット）イベントを通知するためのパケット構造体
 *
 * 車両同士が衝突した際、ぶつけた側が対象（ぶつけられた側）に対して
 * ノックバックの力を適用させるために送信します。
 *
 * @note #pragma pack(push, 1) によりパディングが無効化されています。
 */
struct PacketHitEvent
{
    PacketHeader header;  // 共通ヘッダー
    uint8_t targetId;     //ノックバックを受ける対象のクライアントID 
    float knockbackX;     // X軸方向に加えるノックバックの力
    float knockbackZ;     // Z軸方向に加えるノックバックの力
};

/**
 * @brief マッチング時の準備完了（Ready）を通知するパケット
 */
struct PacketReady
{
    PacketHeader header;  // 共通ヘッダー
    uint8_t isStart;      // 0なら待機中、1ならゲーム開始
};

#pragma pack(pop) // パディング設定を復元