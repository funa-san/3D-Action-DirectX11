/**
 * @file CheckpointTracker.h
 * @brief 1人の車が、コースのチェックポイントを順に通ったかを位置で確かめる
 * @details
 * 進行度は本人の申告なので、申告だけでゴールを認めると「走らずに進行度 3 を送る」だけで完走できてしまう。
 * そこで、サーバーがチェックポイントの通過を数え、通っていない周の分まで進行度を認めない。
 * 座標は UDP で落ちるので、チェックポイントの上の座標が届かなくても、
 * 「前の位置から最高速で走れば、寄ってから今の位置へ来られたか」で通ったことにする（回線の悪い人を落とさない）。
 * ソケットもパケットも知らない。時刻はすべて引数でもらうので、テストプログラムで確かめられる
 */
#pragma once
#include <cstdint>
#include <span>
#include "CourseRules.h"

class CheckpointTracker
{
public:
    /// @brief 車が出せる速さの上限（最高速 3450/秒 × ダッシュ 1.3 に、衝突で押された分などの余裕 1.2）
    static constexpr float MAX_SPEED_PER_SEC = 3450.0f * 1.3f * 1.2f;

    /**
     * @brief 座標が届かなかった時間を、この長さまで大目に見る
     * @details 長いほど回線の悪い人に優しいが、長すぎると、コースの真ん中に止まって座標を間引くだけで全部通ったことになる
     */
    static constexpr uint64_t MAX_GAP_MS = 2000;

    /// @brief 1周にかかる時間の下限（道の一番内側 約 7 万を、ずっとダッシュの速さ 4485/秒 で走っても約15秒。余裕を見て12秒）
    static constexpr uint64_t MIN_LAP_MS = 12000;

    /// @brief GO の時刻がまだ決まっていない時に Start に渡す値（進行度だけを抑え、どの位置も数えない）
    static constexpr uint64_t NOT_STARTED = UINT64_MAX;

    /**
     * @brief レースを始める（GO の時刻が決まった時に呼ぶ）
     * @param checkpoints 1周で通る順のチェックポイント（空なら確かめない。呼んだ後も残る配列を渡す）
     * @param goTimeMs GO のサーバー時刻（これより前の位置は見ない）
     */
    void Start(std::span<const CourseCheckpoint> checkpoints, uint64_t goTimeMs);

    /**
     * @brief 届いた位置で、次のチェックポイントを通ったかを調べる
     * @param x, z 車の位置
     * @param nowMs 受け取ったサーバー時刻
     */
    void OnPosition(float x, float z, uint64_t nowMs);

    /**
     * @brief 申告された進行度を、通ったチェックポイントと矛盾しない値までに抑える
     * @return 通り終えていない周のゴールには届かない値（正しく走っていれば、申告のまま）
     */
    float LimitProgress(float progress) const;

    /// @brief 全部の周のチェックポイントを通ったか（確かめない時は true）
    bool IsCourseCompleted() const;

private:
    std::span<const CourseCheckpoint> m_checkpoints;
    uint64_t m_goTimeMs = 0;
    uint64_t m_lapStartMs = 0;  ///< 今の周を始めた時刻（最初は GO、次からは最後のチェックポイントを通った時）
    int m_passedCount = 0;      ///< 通った数（全部の周の合計）

    bool m_hasPosition = false; ///< GO の後の位置が1つでも届いたか
    float m_lastX = 0.0f;
    float m_lastZ = 0.0f;
    uint64_t m_lastMs = 0;

    /// @brief 前の位置から次のチェックポイントに寄って、今の位置へ来られたか
    bool CouldHavePassed(const CourseCheckpoint& checkpoint, float x, float z, uint64_t nowMs) const;
};
