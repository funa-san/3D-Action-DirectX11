/**
 * @file ReplayClock.h
 * @brief リプレイの再生の時計（今の時刻・一時停止・再生の速さ）
 * @details
 * 時刻は「GOからのミリ秒」。最後まで来たら止まる。速さは決まった段階から選ぶ。
 * 飛ぶ（シーク）時は、車の通信を流し直す必要があるのでシーンが行い、ここには飛んだ先の時刻を入れるだけ。
 * 描画も画面も知らないので、単体でテストできる。
 */
#pragma once
#include <cstdint>
#include <iterator>

class ReplayClock
{
public:
    static constexpr float SPEEDS[] = { 0.25f, 0.5f, 1.0f, 2.0f };            ///< 選べる再生の速さ
    static constexpr int SPEED_COUNT = static_cast<int>(std::size(SPEEDS));   ///< 速さの段階の数
    static constexpr int NORMAL_SPEED_INDEX = 2;                              ///< 等速の番号（最初はこれ）

    /**
     * @brief 再生する範囲を決め、最初から等速で再生する
     * @param startMs 最初の時刻（GOからのミリ秒）
     * @param endMs 最後の時刻
     */
    void Init(int32_t startMs, int32_t endMs);

    /**
     * @brief 時刻を進める（一時停止中は進めない。最後まで来たら止める）
     * @param dtSec このフレームの経過時間（秒）
     */
    void Advance(float dtSec);

    /// @brief 再生と一時停止を切り替える
    void TogglePause() { m_isPaused = !m_isPaused; }

    /// @brief 一番遅い速さで再生する（場面を見返す時）
    void PlayAtSlowest();

    void SpeedUp();                 ///< 1段速くする（一番速ければそのまま）
    void SlowDown();                ///< 1段遅くする（一番遅ければそのまま）
    void SetSpeedIndex(int index);  ///< 速さを選ぶ（範囲の外なら端にそろえる）

    /// @brief 時刻を入れる（飛んだ先。範囲の外なら端にそろえる）
    void SetNowMs(int32_t nowMs);

    /// @brief 範囲の中にそろえた時刻（飛ぶ先を決める時に使う）
    int32_t Clamp(int32_t timeMs) const;

    /// @brief 今の時刻（GOからのミリ秒。小数は切り捨て）
    int32_t GetNowMs() const { return static_cast<int32_t>(m_timeMs); }

    /// @brief 今の再生の速さ（一時停止なら 0）
    float GetPlaybackRate() const { return m_isPaused ? 0.0f : SPEEDS[m_speedIndex]; }

    /// @brief 最後まで再生して止まっているか（もう一度再生する時は最初から）
    bool IsStoppedAtEnd() const { return m_isPaused && GetNowMs() >= m_endMs; }

    int32_t GetStartMs() const { return m_startMs; }
    int32_t GetEndMs() const { return m_endMs; }
    bool IsPaused() const { return m_isPaused; }
    int GetSpeedIndex() const { return m_speedIndex; }

private:
    double m_timeMs = 0.0;   ///< 今の時刻（スローでも1ミリ秒より細かく進むように小数で持つ）
    int32_t m_startMs = 0;   ///< 最初
    int32_t m_endMs = 0;     ///< 最後
    bool m_isPaused = false; ///< 一時停止中か
    int m_speedIndex = NORMAL_SPEED_INDEX; ///< 再生の速さ（SPEEDS の番号）
};