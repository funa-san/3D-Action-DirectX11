/**
 * @file SoundLagMeter.h
 * @brief 他車の音が「本当の音」からどれだけ遅れて鳴ったかを、ms で測る
 * @details
 * ゲームの中の bot は同じ PC で動いているので、通信を通らない本当の操作が分かる。
 * その操作で鳴らした音量（正解）と、届いた操作で鳴らした音量（同期あり・同期なし）を毎フレーム渡すと、
 * 音量が半分を越えた（鳴り始めた）・半分を下回った（止み始めた）時刻どうしの差を、ずれとして残す。
 *
 * - 正解より遅く越えたら +（遅れて鳴った）。先に越えたら −
 * - 片方だけが越えて、PAIR_WINDOW_MS のうちにもう片方が越えなければ、組にしない（短い操作で音量が半分まで届かなかった時など）
 * - 時刻はフレームの時刻なので、1フレーム（約 16ms）の細かさで測る
 * 音を鳴らす窓口も車も知らない、数だけの計算なので、テストでそのまま確かめられる
 */
#pragma once
#include <array>
#include <cstdint>
#include <deque>
#include <map>
#include <tuple>

class SoundLagMeter
{
public:
    /// @brief 比べる側（正解と比べる、届いた操作で鳴らした音）
    enum class Track
    {
        Synced, ///< 同期あり
        Raw,    ///< 同期なし
        Count,
    };

    /// @brief どの音か
    enum class Voice
    {
        Accel, ///< アクセル音
        Curve, ///< ドリフト音
        Count,
    };

    static constexpr float THRESHOLD = 0.5f;          ///< 音量がこれを越えたら鳴り始め、下回ったら止み始めとみなす（0〜1）
    static constexpr uint32_t PAIR_WINDOW_MS = 1000;  ///< 正解と比べる側が、これより離れて越えたら組にしない
    static constexpr uint32_t KEEP_MS = 10000;        ///< 平均と最大を出すのに使う期間（直近だけ。切り替えた後の様子が早く数字に出るように）

    /// @brief 直近のずれのまとめ
    struct Stats
    {
        int count = 0;          ///< 組にできた数
        float averageMs = 0.0f; ///< 平均（+ なら遅れて鳴った）
        int maxMs = 0;          ///< いちばんずれた時（符号つき。大きさで比べる）
        int lastMs = 0;         ///< 最後に測れたずれ
    };

    /**
     * @brief 1フレームぶんの音量を渡す（車ごと・音ごと・比べる側ごとに、毎フレーム呼ぶ）
     * @param carId 車の持ち主の ID
     * @param voice どの音か
     * @param track 比べる側
     * @param truthVolume 本当の操作で鳴らした音量（0〜1。距離をかける前）
     * @param trackVolume 比べる側の音量（0〜1。距離をかける前）
     * @param nowMs このフレームの時刻
     */
    void Observe(uint8_t carId, Voice voice, Track track, float truthVolume, float trackVolume, uint32_t nowMs);

    /// @brief いなくなった車の、組にしかけの記録を捨てる
    void ForgetCar(uint8_t carId);

    /// @brief 全部を捨てる
    void Clear();

    /**
     * @brief 直近 KEEP_MS のずれ
     * @param track 比べる側
     * @param nowMs 今の時刻（古いものを数えないため）
     */
    Stats GetStats(Track track, uint32_t nowMs) const;

private:
    /// @brief 音量が半分を越えた（または下回った）瞬間
    struct Crossing
    {
        uint32_t timeMs = 0;
        bool isRising = false; ///< 越えた（鳴り始め）なら true、下回った（止み始め）なら false
    };

    /// @brief 1台・1つの音・1つの比べる側の記録
    struct Lane
    {
        bool hasPrev = false;
        float prevTruth = 0.0f;
        float prevTrack = 0.0f;
        std::deque<Crossing> pendingTruth; ///< 正解だけが越えて、比べる側をまだ待っているもの
        std::deque<Crossing> pendingTrack; ///< 比べる側だけが越えて、正解をまだ待っているもの
    };

    /// @brief 測れた1つのずれ
    struct Sample
    {
        uint32_t timeMs = 0;
        int lagMs = 0;
    };

    using LaneKey = std::tuple<uint8_t, int, int>; ///< 車・音・比べる側

    std::map<LaneKey, Lane> m_lanes;
    std::array<std::deque<Sample>, static_cast<size_t>(Track::Count)> m_samples; ///< 比べる側ごとの、測れたずれ（古い順）

    /// @brief 越えた瞬間を、相手の側で待っているものと組にする。組にできなければ、自分の側で待たせる
    void Pair(Lane& lane, Track track, const Crossing& crossing, bool isTruth);

    /// @brief 期間より古い記録を捨てる
    static void DropOld(std::deque<Crossing>& crossings, uint32_t nowMs);
};
