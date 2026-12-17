/**
 * @file ItemArbiter.h
 * @brief アイテムの箱の取り合いを、触った時刻で決める
 * @details
 * 届いた順で決めると、回線の速い人がいつも勝つ。そこで請求に入っている「触った時刻（サーバー時計）」で比べる。
 * 最初の請求が届いてから ITEM_DECISION_WINDOW_MS だけ待ち、その間に届いた請求のうち一番早く触った人を勝ちにする。
 * 触った時刻は本人の申告なので、受け取った時刻と矛盾しない範囲に丸め、さらに「その時刻に、本当に箱の近くを走っていたか」を
 * その車が送ってきた座標の履歴（ProgressTrail）で確かめる（クライアント権威＋サーバー側の検証。ゴールの報告と同じ形）。
 * 請求は TCP、座標は UDP なので、触った時刻の座標より先に請求が届くことがある。その時は古い座標で判定せず、
 * 座標が届くまで POSITION_WAIT_MS だけ待ってから判定する（待っている請求がある箱は、窓が閉じても決めない）。
 * ソケットもパケットも知らない。時刻はすべて引数でもらうので、取り合いの場面をテストプログラムで再現して確かめられる
 */
#pragma once
#include <array>
#include <cstdint>
#include <vector>
#include "ItemRules.h"
#include "Validation/ProgressTrail.h"

 /// @brief 請求をどう扱ったか
enum class ItemClaimStatus : uint8_t
{
    Accepted,     ///< 窓に入れた（窓が閉じたら、結果を全員に配る）
    Pending,      ///< 申告した時刻の座標がまだ届いていないので、届くのを待っている（判定は Update で出る）
    NotStarted,   ///< GO より前、またはレース中でない
    UnknownBox,   ///< ない箱の番号
    NoTrail,      ///< 申告した時刻の座標が届いていない（確かめられない）
    TooFar,       ///< 申告した時刻に、箱から遠い所を走っていた
    Duplicate,    ///< 同じ人が同じ箱をもう請求している
    AlreadyTaken, ///< もう決まった箱（結果は配ってある）
    TooLate,      ///< もう決まった箱だが、勝った人より早く触っていた（窓が短すぎたしるし）
};

/// @brief 決まった結果（1つの箱を取るたびに1回）
struct ItemDecision
{
    uint8_t boxId = 0;          ///< 箱の番号
    uint8_t winnerId = 0;       ///< 一番早く触った人
    uint8_t firstArrivedId = 0; ///< 届いた順なら勝っていた人（winnerId と違えば、時刻で決めたことで結果が変わった）
    uint8_t claimCount = 0;     ///< 窓の中に届いた請求の数
    uint64_t winnerTouchMs = 0; ///< 勝った人が触った時刻（丸めた後のサーバー時刻）
    uint64_t respawnMs = 0;     ///< 箱が戻るサーバー時刻
};

/// @brief 座標を待ってから判定した請求（待った後の結果を本人に返すのに使う）
struct ItemDeferredClaim
{
    uint8_t clientId = 0;   ///< 請求した人
    uint8_t boxId = 0;      ///< 箱の番号
    ItemClaimStatus status = ItemClaimStatus::Accepted; ///< 待った後の判定
    uint64_t waitedMs = 0;  ///< 座標を待った時間
};

/// @brief 1レース分の取り合いの記録（ログと、窓の長さを決め直すのに使う）
struct ItemArbiterStats
{
    int waited = 0;    ///< 座標が届くのを待ってから判定した請求の数（増えたら、座標の届く遅れが請求より大きい）
    int decided = 0;   ///< 決めた数
    int contested = 0; ///< 2人以上の請求が窓に入った数
    int reordered = 0; ///< 届いた順と時刻順で、勝った人が変わった数
    int tooLate = 0;   ///< 窓に遅れたが、時刻では勝っていた請求の数（増えたら窓を延ばす）
    int tooFar = 0;    ///< 申告した時刻に箱から遠かったので、受け付けなかった請求の数
    int noTrail = 0;   ///< 申告した時刻の座標が無く、確かめられなかった請求の数
    int clamped = 0;   ///< 触った時刻が届いた時刻と矛盾していて、丸めた数
};

/// @brief 申告した時刻の座標が届くのを待つ上限の、ふだんの値
constexpr uint64_t ITEM_POSITION_WAIT_MS = 500;

/**
 * @brief 取り合いの閾値（ふだんは ItemRules.h などの値のまま）
 * @details 窓の長さを変えながら「公平さ」と「待ち時間」を測る時だけ、測定用のテストが別の値を渡す。
 * 閾値を定数のままにすると、値を変えるたびにビルドし直しになり、組み合わせを一度に測れない
 */
struct ItemArbiterConfig
{
    uint32_t decisionWindowMs = ITEM_DECISION_WINDOW_MS; ///< 最初の請求が届いてから、結果を決めるまで待つ長さ
    uint64_t positionWaitMs = ITEM_POSITION_WAIT_MS;     ///< 触った時刻の座標が届くのを待つ上限
};

class ItemArbiter
{
public:
    ItemArbiter() = default;

    /// @param config 閾値（測定用。ふだんは引数なしで作る）
    explicit ItemArbiter(const ItemArbiterConfig& config) : m_config(config) {}

    static constexpr int MAX_CLAIMS_PER_BOX = MAX_RACE_PLAYERS; ///< 1つの窓に入る請求の上限（部屋の定員と同じ）

    /**
     * @brief 申告した時刻の座標が届くのを待つ上限
     * @details
     * 座標の届く遅れ（回線の遅れ + 送る間隔 + ロスで抜けた分）を覆える長さにする。
     * 長いほど取り合いの結果が届くのも遅れる。過ぎたら、それまでに届いた座標で判定する
     */
    static constexpr uint64_t POSITION_WAIT_MS = ITEM_POSITION_WAIT_MS;

    /**
     * @brief レースを始める（GO の時刻が決まった時に呼ぶ。箱はすべて空きに戻る）
     * @param goTimeMs GO のサーバー時刻（これより前に触ったことにはできない）
     */
    void Start(uint64_t goTimeMs);

    /// @brief レースを終える（以後の請求は受け付けず、待っている請求も捨てる）
    void Stop();

    /**
     * @brief 請求を1つ受け取る
     * @param clientId 請求した人
     * @param boxId 箱の番号
     * @param touchServerMs 触った時刻（本人の申告。サーバー時計の下位32bit）
     * @param trail 中継した座標の履歴（申告した時刻に、箱の近くを走っていたかを確かめる）
     * @param nowMs 受け取ったサーバー時刻
     * @return どう扱ったか（Pending なら、判定は後の Update で出る）
     */
    ItemClaimStatus Claim(uint8_t clientId, uint8_t boxId, uint32_t touchServerMs, const ProgressTrail& trail, uint64_t nowMs);

    /**
     * @brief 座標を待っていた請求を判定し、窓が閉じた箱を決め、時刻が来た箱を空きに戻す（毎回のループで呼ぶ）
     * @param nowMs 今のサーバー時刻
     * @param trail 中継した座標の履歴
     * @param outDecisions 今回決まった結果の追加先
     * @param outDeferred 今回判定した、座標を待っていた請求の追加先
     */
    void Update(uint64_t nowMs, const ProgressTrail& trail,
        std::vector<ItemDecision>& outDecisions, std::vector<ItemDeferredClaim>& outDeferred);

    /// @brief 箱が誰かの請求を待っている途中か（受け付けなかった請求に、別に返事をするかを決めるのに使う）
    bool IsDeciding(uint8_t boxId) const;

    /// @brief このレースの取り合いの記録
    const ItemArbiterStats& GetStats() const { return m_stats; }

private:
    /// @brief 箱の状態
    enum class BoxPhase : uint8_t
    {
        Available, ///< 空き
        Deciding,  ///< 請求が届き、窓が閉じるのを待っている
        Taken,     ///< 取られた（戻るのを待っている）
    };

    /// @brief 窓の中の請求1つ（届いた順に並べる）
    struct ClaimEntry
    {
        uint8_t clientId = 0;
        uint64_t touchMs = 0; ///< 丸めた後の、触ったサーバー時刻
    };

    /// @brief 箱1つ分
    struct Box
    {
        BoxPhase phase = BoxPhase::Available;
        uint64_t availableFromMs = 0; ///< 空きになった時刻（これより前に触ったことにはできない）
        uint64_t decideAtMs = 0;      ///< 窓が閉じる時刻
        uint64_t winnerTouchMs = 0;   ///< 最後に勝った人が触った時刻（窓に遅れた請求と比べる）
        uint64_t respawnMs = 0;       ///< 戻る時刻
        std::array<ClaimEntry, MAX_CLAIMS_PER_BOX> claims{};
        int claimCount = 0;
    };

    /// @brief 座標が届くのを待っている請求
    struct PendingClaim
    {
        uint8_t clientId = 0;
        uint8_t boxId = 0;
        uint64_t touchMs = 0;    ///< 丸めた後の、触ったサーバー時刻
        uint64_t receivedMs = 0; ///< 請求が届いたサーバー時刻
    };

    ItemArbiterConfig m_config; ///< 閾値（窓の長さと、座標を待つ上限）
    std::array<Box, ITEM_BOX_COUNT> m_boxes{};
    std::vector<PendingClaim> m_pending; ///< 座標を待っている請求（1人1箱に1つまで）
    bool m_isActive = false; ///< レース中か
    uint64_t m_goTimeMs = 0; ///< GO のサーバー時刻
    ItemArbiterStats m_stats;

    /**
     * @brief 座標の履歴で確かめてから、箱の窓に入れる
     * @param clientId 請求した人
     * @param boxId 触った箱
     * @param touchMs 丸めた後の、触ったサーバー時刻
     * @param trail 請求した人の座標の履歴（その時刻に箱の近くにいたかを確かめる）
     * @param nowMs 今のサーバー時刻（窓を開く時刻になる）
     */
    ItemClaimStatus Judge(uint8_t clientId, uint8_t boxId, uint64_t touchMs, const ProgressTrail& trail, uint64_t nowMs);

    /// @brief 座標が届いた、または待つ上限を過ぎた請求を判定する
    void ResolvePending(uint64_t nowMs, const ProgressTrail& trail, std::vector<ItemDeferredClaim>& outDeferred);

    /// @brief その箱に、座標を待っている請求があるか（あれば窓が閉じても決めない。先に触った人かもしれないので）
    bool HasPending(uint8_t boxId) const;

    /**
     * @brief 申告された時刻を、受け取った時刻と矛盾しない範囲に丸める
     * @details 未来の時刻は今に、ITEM_MAX_CLAIM_AGE_MS より古い時刻はそこまでに、GO より前は GO にする
     * @return 丸めた後のサーバー時刻（64bit）
     */
    uint64_t ClampTouchTime(uint32_t touchServerMs, uint64_t nowMs);

    /// @brief 時刻が来ていれば、取られた箱を空きに戻す
    static void RespawnIfDue(Box& box, uint64_t nowMs);

    /**
     * @brief 窓の中の請求から勝った人を決める（一番早く触った人。同じ時刻なら ID の小さい人）
     * @details 順位と同じ決まり（同じなら ID の小さい方）にそろえ、どの端末から見ても同じ結果になるようにする
     */
    static ItemDecision Decide(uint8_t boxId, const Box& box);
};