/**
 * @file ProgressTrail.h
 * @brief 各車の進行度を、その状態を計算した時刻と一緒に数秒分残す（アイテムの請求を確かめるのに使う）
 * @details
 * アイテムの請求は「この時刻に触った」という本人の申告。今の位置だけを見ると、箱に着いた人が
 * 「少し前に触った」と嘘をつけば、本当に先に触った人に勝ててしまう。
 * そこで、その車が自分で送ってきた座標の履歴から「申告した時刻に、本当に箱の近くを走っていたか」を確かめる。
 * 履歴の時刻も申告の時刻も、同じクライアントの時計合わせから出た値なので、時計のずれは両方に同じだけ乗る
 * （比べる時に打ち消し合う）。
 * ソケットもパケットも知らない。時刻はすべて引数でもらうので、テストプログラムで確かめられる
 */
#pragma once
#include <array>
#include <cstdint>
#include <optional>
#include <vector>
#include "Connection/Packet.h"

class ProgressTrail
{
public:
    static constexpr int SAMPLES_PER_CLIENT = 128;     ///< 1人分に残す数（操作が変わるたびに送って 60回/秒 になっても約2秒。請求の時刻を丸める1秒より長く）
    static constexpr int32_t MAX_SAMPLE_AGE_MS = 2000; ///< これより古い時刻の状態は残さない（届くのが遅すぎる）
    static constexpr int32_t MAX_FUTURE_MS = 100;      ///< これより未来の時刻の状態は残さない（時計合わせの誤差は数 ms）
    static constexpr uint64_t MAX_HOLD_MS = 250;       ///< 最後に残した時刻より後を聞かれたら、この間だけ最後の値で答える

    ProgressTrail() : m_trails(MAX_PLAYERS) {}

    /// @brief Record で残したか、残さなかった理由（残らないとアイテムの請求を確かめられないので、ログで原因を見る）
    enum class RecordResult
    {
        Recorded,   ///< 残した
        NotFinite,  ///< 進行度が数でない
        TooOld,     ///< 状態の時刻が MAX_SAMPLE_AGE_MS より古い
        TooFuture,  ///< 状態の時刻が MAX_FUTURE_MS より未来
        OutOfOrder, ///< 最後に残したものより古い（順番が入れ替わって届いた）
    };

    /**
     * @brief 中継した車の状態を1つ残す
     * @param clientId 送った人
     * @param stateServerMs その状態を計算した時刻（パケットの sendTimeMs。サーバー時計の下位32bit）
     * @param progress スタートからの進行度
     * @param nowMs 受け取ったサーバー時刻
     * @return 残したか、残さなかった理由
     */
    RecordResult Record(uint8_t clientId, uint32_t stateServerMs, float progress, uint64_t nowMs);

    /**
     * @brief ある時刻の進行度を、前後に残した2つの間を補間して求める
     * @param clientId 調べる人
     * @param timeMs 調べるサーバー時刻
     * @return 残した範囲の外（古すぎる・新しすぎる・まだ何も無い）なら nullopt
     */
    std::optional<float> GetProgressAt(uint8_t clientId, uint64_t timeMs) const;

    /**
     * @brief その時刻か、それより後の状態がもう届いているか
     * @details 届いていれば、その時刻の進行度は前後の2つから補間できる（最後の値で答える「推測」にならない）
     * @param clientId 調べる人
     * @param timeMs 調べるサーバー時刻
     */
    bool HasStateAtOrAfter(uint8_t clientId, uint64_t timeMs) const;

    /// @brief その人の履歴を消す（切断した時）
    void Forget(uint8_t clientId);

private:
    /// @brief 残した状態1つ
    struct Sample
    {
        uint64_t timeMs = 0; ///< 計算した時刻（サーバー時計、64bit に直したもの）
        float progress = 0.0f;
    };

    /// @brief 1人分（古い順に輪のように使う）
    struct Trail
    {
        std::array<Sample, SAMPLES_PER_CLIENT> samples{};
        int count = 0; ///< 残している数
        int next = 0;  ///< 次に書く位置
    };

    std::vector<Trail> m_trails; ///< ID が添字（256人分なので、スタックに置かないよう vector にする）

    /// @brief 古い方から数えて i 番目
    static const Sample& At(const Trail& trail, int i);
};