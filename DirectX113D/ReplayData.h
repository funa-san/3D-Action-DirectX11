/**
 * @file ReplayData.h
 * @brief 1レース分の記録（自車の物理の結果・届いた他車のパケット・送った自車のパケット）と、そのファイルの読み書き
 * @details
 * 自車は物理のステップごとの結果（位置・向き・速度・操作）を残す。再生では物理を回さず、この結果をなぞる。
 * 他車は「届いたパケットそのもの」と「届いた時刻」を残す（パケットキャプチャ）。
 * 再生では、ゲーム本編と同じ受信の処理（RemoteCarSync → RemoteCarManager）にもう一度流すので、
 * 他車の予想の方式や悪い回線の再現を変えて、同じ通信で何度でも見比べられる。
 * 自分が送ったパケットも残す。相手に届くまでの時間だけ遅らせて同じ受信の処理に流すと、
 * 「相手の画面に映っていた自車」を再現でき、本当の位置（自車の記録）と並べて見られる。
 * アイテムの取り合いは「自分が触れた時刻」と「届いた結果」を残す。再生では箱の見え方をこの記録から決め、取り合いの場面へ飛べる。
 * 時刻はすべて「GOからのミリ秒」で残す（GO より前は負）。端末の時計の値はファイルに入れない。
 * ファイルの形を知っているのはこのクラスだけ。
 */
#pragma once
#include "NetworkPacket.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

 /// @brief 自車の、物理の1ステップ分の結果
struct ReplayCarFrame
{
    int32_t timeMs = 0;  ///< GOからの時刻
    float posX = 0.0f, posY = 0.0f, posZ = 0.0f;
    float rotX = 0.0f, rotY = 0.0f, rotZ = 0.0f;
    float velX = 0.0f;   ///< 速度X（1/60秒あたり。タイヤの回転に使う）
    float velZ = 0.0f;   ///< 速度Z
    float turn = 0.0f;   ///< ハンドル操作（-1〜1。前輪の角度に使う）
    bool handbrake = false; ///< サイドブレーキ中か
};

/// @brief 届いた他車のパケット1つ
struct ReplayPacket
{
    int32_t receivedMs = 0; ///< GOからの、届いた時刻（悪い回線の再現を掛ける前）
    PacketCarUpdate packet; ///< 届いたパケット（そのまま）
};

/// @brief 送った自車のパケット1つ
struct ReplaySentPacket
{
    int32_t sentMs = 0;     ///< GOからの、送った時刻
    PacketCarUpdate packet; ///< 送ったパケット（連番は送った順に振り直してある。トークンは入っていない）
};

/// @brief アイテムの取り合いの出来事の種類
enum class ReplayItemEventType : uint8_t
{
    Touch = 0,  ///< 自分が箱に触れた（仮に取った）
    Result = 1, ///< サーバーの結果が届いた（ソロは、その場で決めた結果）
};

/// @brief アイテムの取り合いの出来事1つ
struct ReplayItemEvent
{
    int32_t timeMs = 0;                      ///< GOからの時刻（触れた時刻、または結果が届いた時刻）
    ReplayItemEventType type = ReplayItemEventType::Touch;
    uint8_t boxId = 0;                       ///< 箱の番号
    uint8_t winnerId = NO_ITEM_WINNER;       ///< 結果のみ：取った人（NO_ITEM_WINNER なら誰も取っていない）
    uint8_t firstArrivedId = NO_ITEM_WINNER; ///< 結果のみ：届いた順なら取っていた人
    int32_t respawnMs = 0;                   ///< 結果のみ：箱が戻る、GOからの時刻
};

/// @brief 1レース分の記録
struct ReplayData
{
    uint8_t myClientId = 0;      ///< 記録した人のID
    uint32_t goServerMs = 0;     ///< GOのサーバー時刻（パケットの送信時刻はサーバー時計なので、再生の時刻をこれで直す）
    uint32_t carParamsHash = 0;  ///< 記録した時の車の性能のハッシュ（違うと、物理の予想が記録した時と変わる）
    uint32_t rttMs = 0;          ///< レース中に測った、サーバーとの往復時間（相手に届くまでの時間の目安）
    std::vector<ReplayCarFrame> localFrames;   ///< 自車（時刻の早い順）
    std::vector<ReplayPacket> packets;         ///< 他車のパケット（届いた順）
    std::vector<ReplaySentPacket> sentPackets; ///< 送った自車のパケット（送った順）
    std::vector<ReplayItemEvent> itemEvents;   ///< アイテムの取り合いの出来事（起きた順）

    /// @brief 記録の最初の時刻（どの記録よりも前）
    int32_t GetStartMs() const;

    /// @brief 記録の最後の時刻（どの記録よりも後）
    int32_t GetEndMs() const;

    /**
     * @brief ファイルに書く
     * @param path 書き込む先
     * @return 書けたら true
     */
    bool SaveToFile(const std::string& path) const;

    /**
     * @brief ファイルから読む
     * @param path 読む元
     * @return 読めなければ nullopt（形が違う・壊れている・通信仕様のバージョンが違う）
     */
    static std::optional<ReplayData> LoadFromFile(const std::string& path);

    /**
     * @brief 記録を置くフォルダに、日時の付いた名前のパスを作る（フォルダが無ければ作る）
     * @return 例：Replay/replay_20261011_153000.sdrp
     */
    static std::string MakeNewFilePath();

private:
    static constexpr char MAGIC[4] = { 'S', 'D', 'R', 'P' }; ///< ファイルの先頭（このゲームの記録か見分ける）
    static constexpr uint16_t FILE_VERSION = 4;               ///< ファイルの形を変えたら上げる（2：送ったパケットと RTT、3：アイテムの取り合いの出来事を足した、4：座標のパケットを量子化した 37バイトの形で残す）
    static constexpr uint32_t MAX_RECORDS = 1'000'000;        ///< 読む数の上限（壊れたファイルで巨大な確保をしないため）
};