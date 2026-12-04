/**
 * @file ReplayRecorder.h
 * @brief レース中に、自車の物理の結果・届いた他車のパケット・送った自車のパケット・アイテムの取り合いを集める
 * @details
 * 記録する所は「自分に届いた後」と「自分が送る所」なので、サーバーを通しても P2P で直接届いても同じように記録できる。
 * 時刻はレース中は端末の時計の値のまま残し、ファイルにする時に GO からの時刻に直す（GO の時刻は途中で届くため）。
 * パケットの中身は読まない（そのまま残すだけ）。
 */
#pragma once
#include "Game/Replay/ReplayData.h"
#include "Network/Sync/RemoteCarSync.h"
#include "Network/Session/IRaceNetwork.h"
#include "Engine/Utility/TransformData.h"
#include "Game/Car/ICarInput.h"
#include "Game/Item/ItemEvents.h"

#include <cstdint>
#include <optional>
#include <vector>

class ReplayRecorder
{
public:
    /**
     * @brief 記録を始める（レース画面の初期化で呼ぶ）
     * @param myClientId 自分のID
     * @param carParamsHash 車の性能のハッシュ（再生する時に、同じ性能かを確かめる）
     */
    void Begin(uint8_t myClientId, uint32_t carParamsHash);

    /**
     * @brief GOの時刻を覚える（決まったら毎フレーム呼んでいい。2回目からは何もしない）
     * @param goLocalMs GOのローカル時刻
     * @param goServerMs GOのサーバー時刻（ソロならローカル時刻と同じ値）
     * @param rttMs サーバーとの往復時間（相手に届くまでの時間の目安。ソロなら 0）
     */
    void SetGoTime(uint32_t goLocalMs, uint32_t goServerMs, uint32_t rttMs);

    /**
     * @brief 自車の物理を1ステップ進めた結果を残す（衝突の押し戻しの後に呼ぶ）
     * @param stepTimeMs そのステップの時刻（ローカル時計）
     * @param pose 物理が動かした姿勢
     * @param velX 速度X（1/60秒あたり）
     * @param velZ 速度Z
     * @param input そのステップの操作
     */
    void RecordLocalStep(uint32_t stepTimeMs, const TransformData& pose, float velX, float velZ, const CarInputState& input);

    /**
     * @brief このフレームに届いた他車のパケットを残す
     * @param packets 届いたパケット（悪い回線の再現を掛ける前のもの）
     */
    void RecordPackets(const std::vector<CapturedCarPacket>& packets);

    /**
     * @brief このフレームに送った自車のパケットを残す
     * @param packets 送ったパケット
     */
    void RecordSentPackets(const std::vector<SentCarPacket>& packets);

    /**
     * @brief アイテムの知らせ（触れた・取り合いの結果）を受け取って残すように登録する（レース画面の初期化で1回呼ぶ）
     * @details アイテムの側はリプレイを知らずに知らせるだけ。何を残すかは、受け取るこのクラスが決める
     * @param events アイテムの知らせ（このクラスより先に消えない物。持ち主は GameScene）
     */
    void SubscribeItemEvents(ItemEventQueue& events);

    /**
     * @brief 自分がアイテムの箱に触れたことを残す（仮に取った時）
     * @param boxId 触れた箱
     * @param touchLocalMs 触れたローカル時刻（物理のステップの中で補間した値）
     */
    void RecordItemTouch(uint8_t boxId, uint32_t touchLocalMs);

    /**
     * @brief アイテムの取り合いの結果を残す
     * @param outcome 結果（オンラインはサーバーから届いたもの、ソロはその場で決めたもの）
     * @param receivedLocalMs 結果が届いた（決まった）ローカル時刻
     */
    void RecordItemResult(const ItemOutcome& outcome, uint32_t receivedLocalMs);

    /**
     * @brief ここまでの記録を、GO からの時刻に直してまとめる
     * @return GO の時刻がまだ決まっていなければ nullopt
     */
    std::optional<ReplayData> BuildData() const;

    /// @brief 何か記録したか
    bool HasRecords() const { return !m_frames.empty() || !m_packets.empty() || !m_sentPackets.empty() || !m_itemEvents.empty(); }

private:
    /// 残す数の上限（物理の60Hzで10分。忘れて走り続けてもメモリを使い切らないように）
    static constexpr size_t MAX_FRAMES = 60 * 60 * 10;
    /// 届いたパケットの上限（3台が30Hzで10分）
    static constexpr size_t MAX_PACKETS = 3 * 30 * 60 * 10;
    /// 送ったパケットの上限（物理の60Hzで毎回送っても10分）
    static constexpr size_t MAX_SENT_PACKETS = 60 * 60 * 10;
    /// アイテムの取り合いの出来事の上限（1レースでは多くて数十）
    static constexpr size_t MAX_ITEM_EVENTS = 10000;

    /// @brief 端末の時計のままの、アイテムの取り合いの出来事
    struct LocalItemEvent
    {
        uint32_t timeMs = 0;         ///< 触れた時刻、または結果が届いた時刻
        uint32_t respawnLocalMs = 0; ///< 結果のみ：箱が戻る時刻
        ReplayItemEvent itemEvent;   ///< 時刻以外（時刻はファイルにする時に入れる）
    };

    /// @brief 端末の時計のままの、自車の1ステップ
    struct LocalFrame
    {
        uint32_t timeMs = 0;
        ReplayCarFrame frame; ///< 時刻以外（timeMs はファイルにする時に入れる）
    };

    uint8_t m_myClientId = 0;
    uint32_t m_carParamsHash = 0;
    bool m_hasGoTime = false;
    uint32_t m_goLocalMs = 0;
    uint32_t m_goServerMs = 0;
    uint32_t m_rttMs = 0;

    std::vector<LocalFrame> m_frames;           ///< 自車（端末の時計のまま）
    std::vector<CapturedCarPacket> m_packets;   ///< 他車のパケット（端末の時計のまま）
    std::vector<SentCarPacket> m_sentPackets;   ///< 送った自車のパケット（端末の時計のまま。連番は振り直してある）
    std::vector<LocalItemEvent> m_itemEvents;   ///< アイテムの取り合いの出来事（端末の時計のまま）
    uint32_t m_nextSentSequence = 1;            ///< 送ったパケットに振る連番
};