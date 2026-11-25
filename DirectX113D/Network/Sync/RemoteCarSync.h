/**
 * @file RemoteCarSync.h
 * @brief 他車の受信（通信の層）
 * @details
 * 通信はしない。受信したパケットを反映時刻まで預かり、時刻が来たら RemoteCarState（ゲームの型）に直して渡す。
 * パケットの形を知っているのは、受け取る側ではここまで。他車の GameObject と表示はゲーム側（RemoteCarManager）が持つ。
  * 遅れて届いた古いパケットを捨てる判定は、渡す直前のここだけで行う（連番もここで覚える）
 * 時刻は自分で時計を読まず、すべて外から受け取る（リプレイでは、ファイルの時刻で同じ処理をもう一度動かすため）
 */
#pragma once
#include "NetworkPacket.h"
#include "Domain/Car/RemoteCarState.h"
#include "Network/Session/ClockSync.h"
#include "Network/Session/LobbyRoom.h"

#include <array>
#include <cstdint>
#include <queue>
#include <unordered_map>
#include <vector>

 /// @brief 届いた他車のパケットと、届いた時刻（悪い回線の再現を掛ける前。リプレイの記録に使う）
struct CapturedCarPacket
{
    PacketCarUpdate packet;       ///< 届いたパケット（そのまま）
    uint32_t receivedLocalMs = 0; ///< 届いたローカル時刻
};

class RemoteCarSync
{
public:
    /**
     * @brief 受信した状態を、反映する時刻を付けて預かる
     * @param packet 受信したパケット（自分のものと、捨てるものは呼び出し側で除く）
     * @param releaseLocalMs 反映するローカル時刻（届いた時刻に、人工遅延と揺れを足した時刻）
     */
    void Enqueue(const PacketCarUpdate& packet, uint32_t releaseLocalMs);

    /**
     * @brief 反映時刻が来たパケットを、ゲームの型に直して取り出す
     * @details その人に渡したものより古いパケットと、部屋にいない人のパケットは、ここで捨てる
     * @param nowLocalMs 今のローカル時刻（ゲームでは時計の値、リプレイでは再生中の時刻）
     * @param clockSync 時計合わせ（送信からの経過時間を求めるのに使う）
     * @param room 部屋（退出した人の車を、遅れて届いたパケットで復活させないため）
     * @param out 取り出した状態を足す先
     */
    void TakeDueStates(uint32_t nowLocalMs, const ClockSync& clockSync, const LobbyRoom& room, std::vector<RemoteCarState>& out);

    /**
     * @brief 退出した人の連番を忘れる
     * @details 同じIDが次の試合で別の人に割り当てられても、古い連番で弾かれないように
     * @param id 退出した人のID
     */
    void RemoveCar(uint8_t id);

    /// @brief レースごとの状態（預かり中のパケット・連番・捨てた数）を捨てる
    void Clear();

    /// @brief 捨てた古いパケットの数を表示する
    void DrawDebugGUI();

    /// @brief 遅れて届き、捨てた古いパケットの数
    int GetStalePacketCount() const { return m_stalePacketCount; }

    /**
     * @brief 相手1人ぶんの回線の様子（遅れとロス）
     * @param id 相手のID
     * @return まだ1つも届いていなければ、全部 0 の値
     */
    PeerLinkStats GetLinkStats(uint8_t id) const;

    /**
     * @brief 座標のパケットを、外挿に使う動きに直す（受け手がする変換）
     * @details 送り手もこれを通すと、受け手と同じ値（1バイトに縮めた操作など）で外挿できる（SenderDeadReckoning）
     * @param packet 座標のパケット
     * @return 位置・秒あたりの速度・向き・操作・道路の上か
     */
    static RemoteMotion ToMotion(const PacketCarUpdate& packet);

private:
    static constexpr uint32_t MAX_TRUSTED_PACKET_AGE_MS = 1000; ///< これより古い送信時刻は時計のずれとみなす

    /// @brief 反映する時刻を付けて預かっているパケット
    struct DelayedCarUpdate
    {
        PacketCarUpdate packet;      ///< パケット本体
        uint32_t releaseLocalMs = 0; ///< 反映するローカル時刻
        uint64_t arrivalOrder = 0;   ///< 届いた順の番号（反映時刻が同じ時の順番に使う）
    };

    /**
     * @brief 反映時刻が早いものほど先に取り出す（std::priority_queue 用）
     * @details priority_queue は同じ値どうしの順番を保たない。
     * 揺れが 0 だと同じフレームに届いた分が同じ反映時刻になるので、届いた順の番号で決める。
     * 時刻は 32bit で一周するので、大小ではなく差の符号で比べる
     */
    struct ReleasesLater
    {
        bool operator()(const DelayedCarUpdate& a, const DelayedCarUpdate& b) const
        {
            const int32_t diffMs = static_cast<int32_t>(a.releaseLocalMs - b.releaseLocalMs);
            if (diffMs != 0) return diffMs > 0;
            return a.arrivalOrder > b.arrivalOrder;
        }
    };

    std::unordered_map<uint8_t, uint32_t> m_latestSequences; ///< IDごとの、最後に渡した連番（古いパケットを捨てる判定に使う）

    static constexpr int LOSS_WINDOW = 100;          ///< ロスを数える、最近のパケットの数
    static constexpr float DELAY_SMOOTHING = 0.1f;   ///< 遅れをなめらかにする割合（1つ届くごとに、新しい値をこれだけ混ぜる）

    /// @brief 相手1人ぶんの回線の測り方（最近のパケットが届いたか・遅れ）
    struct LinkMeter
    {
        std::array<uint8_t, LOSS_WINDOW> isLost{}; ///< 最近のパケットが届かなかったか（輪のように上書きする）
        int next = 0;      ///< 次に書く場所
        int count = 0;     ///< 書いた数（LOSS_WINDOW まで）
        int lostSum = 0;   ///< 書いた中で、届かなかった数
        float delayMs = 0.0f;
        bool hasDelay = false;

        /// @brief パケット1つぶんの結果を足す（古いものは押し出す）
        void Push(bool lost);
    };
    std::unordered_map<uint8_t, LinkMeter> m_linkMeters; ///< IDごとの回線の測り方

    /**
     * @brief 新しいパケットが届いたことを、回線の測り方に足す（連番の抜けをロスとして数える）
     * @param id 相手のID
     * @param sequence 届いた連番
     * @param state 直した状態（遅れを読む）
     */
    void RecordArrival(uint8_t id, uint32_t sequence, const RemoteCarState& state);

    /// 反映を待っているパケット（揺れで反映時刻が前後するので、届いた順ではなく反映時刻の早い順に取り出す）
    std::priority_queue<DelayedCarUpdate, std::vector<DelayedCarUpdate>, ReleasesLater> m_delayedPackets;
    uint64_t m_nextArrivalOrder = 0; ///< 次に預かるパケットに付ける番号

    int m_stalePacketCount = 0; ///< 新しいものより後に反映の番が来て、捨てた古いパケットの数

    /**
     * @brief 最後に渡したものより新しいパケットか
     * @details 揺れで順番が入れ替わった古いパケットを反映すると、車が過去の位置へ戻ってしまうため
     * @param id 持ち主のID
     * @param sequence パケットの連番
     * @return その人のパケットがまだ1つも渡されていないか、連番が新しければ true
     */
    bool IsNewerThanLatest(uint8_t id, uint32_t sequence) const;

    /**
     * @brief パケットをゲームの型に直す（パケットの形を知っているのはここだけ）
     * @param packet 届いたパケット
     * @param clockSync 時計合わせ
     * @param nowLocalMs 受け取ったローカル時刻
     * @param nowServerMs 受け取ったサーバー時刻
     * @return 届いた状態
     */
    static RemoteCarState ToRemoteCarState(const PacketCarUpdate& packet, const ClockSync& clockSync,
        uint32_t nowLocalMs, uint32_t nowServerMs);

    /**
     * @brief パケットが送信されてから今までの時間を求める
     * @param packet 届いたパケット
     * @param clockSync 時計合わせ
     * @param nowServerMs 現在のサーバー時刻
     * @return 経過時間(ms)。時計が合っていないなど信用できなければ 0
     */
    static uint32_t GetPacketAgeMs(const PacketCarUpdate& packet, const ClockSync& clockSync, uint32_t nowServerMs);
};