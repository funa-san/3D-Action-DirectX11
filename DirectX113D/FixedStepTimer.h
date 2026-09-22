/**
 * @file FixedStepTimer.h
 * @brief 可変のフレーム時間を、固定間隔のステップ回数に変換する
 * @details 物理を常に同じ間隔で進め、PCの性能やフレームレートで挙動が変わらないようにする
 */
#pragma once
#include <cstdint>

class FixedStepTimer
{
public:
    static constexpr float STEP_SEC = 1.0f / 60.0f; ///< 1ステップの時間
    static constexpr int MAX_STEPS_PER_FRAME = 5;   ///< 1フレームで回す上限（処理落ちが連鎖しないように）

    /**
     * @brief フレームの経過時間を足し、今回回すステップ数を返す
     * @param dt フレームの経過時間（秒）
     * @return 回すステップ数
     */
    int Advance(float dt);

    /// @brief 直前のステップから次のステップまでの進み具合（0〜1、表示の補間に使う）
    float GetAlpha() const;

    /**
     * @brief ステップが表す時刻を求める
     * @param frameNowMs このフレームの現在時刻
     * @param stepIndex 何番目のステップか（0から）
     * @param stepCount このフレームで回すステップ数
     * @return そのステップの時刻
     */
    uint32_t GetStepTimeMs(uint32_t frameNowMs, int stepIndex, int stepCount) const;

private:
    static constexpr float TIME_EPSILON_SEC = 0.00001f; ///< 浮動小数の誤差の吸収

    float m_accumulatorSec = 0.0f; ///< まだステップに使っていない時間
};