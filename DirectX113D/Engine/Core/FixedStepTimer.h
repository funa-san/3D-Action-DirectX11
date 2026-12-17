/**
 * @file FixedStepTimer.h
 * @brief 可変のフレーム時間を、固定間隔のステップ回数に変換する
 * @details 物理を常に同じ間隔で進め、PCの性能やフレームレートで挙動が変わらないようにする
 */
#pragma once
#include <cstdint>

/**
 * @class FixedStepTimer
 * @brief フレームの経過時間をためて、60Hz の物理を何回回すかを決める
 * @details
 * @code
 * const int steps = m_fixedStep.Advance(dt);
 * for (int i = 0; i < steps; ++i) { 物理を1ステップ進める; }
 * 表示 = 前のステップと最新のステップを GetAlpha() の割合で混ぜる;
 * @endcode
 */
class FixedStepTimer
{
public:
    static constexpr float STEP_SEC = 1.0f / 60.0f; ///< 1ステップの時間
    static constexpr int MAX_STEPS_PER_FRAME = 5;   ///< 1フレームで回す上限（処理落ちが連鎖しないように）

    /// 1ステップの時間をミリ秒に丸めたもの（17。本当は 16.67 なので、ずれは最高速でも 1 くらい）
    static constexpr uint32_t STEP_MS = static_cast<uint32_t>(STEP_SEC * 1000.0f + 0.5f);

    /**
     * @brief 補間した表示が表している時刻を求める
     * @details
     * 表示は「1つ前のステップ」と「最新のステップ」を、余りの時間の割合で混ぜている。
     * 最新のステップは「今 − 余り」の時刻なので、混ぜた結果は余りに関係なく、いつも「今 − 1ステップ」になる。
     * 他車もこの時刻で描くと、自車との並びが正しくなる
     * @param frameNowMs このフレームの現在時刻
     * @return 表示が表している時刻
     */
    static uint32_t GetRenderTimeMs(uint32_t frameNowMs) { return frameNowMs - STEP_MS; }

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

    /**
     * @brief ステップの刻みを、指定した時刻にそろえる（その時刻にちょうどステップが来るようにする）
     * @details
     * 余りの時間だけを変えるので、ずれるのは1ステップ未満。車が止まっている間（GO までのカウントダウン中）に呼ぶ。
     * 全員が GO の時刻にそろえると、FPS やフレームの区切りに関係なく、同じ時刻のステップから動き出せる
     * @param frameNowMs このフレームの現在時刻
     * @param anchorMs そろえたい時刻
     */
    void AlignTo(uint32_t frameNowMs, uint32_t anchorMs);

private:
    static constexpr float TIME_EPSILON_SEC = 0.00001f; ///< 浮動小数の誤差の吸収

    float m_accumulatorSec = 0.0f; ///< まだステップに使っていない時間
};