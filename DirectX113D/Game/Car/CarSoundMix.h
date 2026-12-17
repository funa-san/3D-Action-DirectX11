/**
 * @file CarSoundMix.h
 * @brief 車の走行音の決め方（いつ鳴らすか・どれだけの大きさで、どちらの耳から聞こえるか）
 * @details
 * 自車の CarSoundComponent と、他車の RemoteCarSounds が同じ決め方を使う（自車と他車で、鳴る条件がずれないように）。
 * 音を鳴らす窓口も車の部品も知らない、数だけの計算なので、テストでそのまま確かめられる。
 *
 * 向きは物理と同じ：yaw 0 の車は -Z を向き、前は (-sin, -cos)、右は (-cos, sin)
 */
#pragma once
#include "CarPhysicsCore.h"

namespace CarSoundMix
{
    // ---- いつ鳴らすか ----
    constexpr float ACCEL_PRESSED = 0.1f;   ///< これより前へ踏み込んだら、アクセル音を鳴らす
    constexpr float DRIFT_MIN_SPEED = 5.0f; ///< これより遅いと、ドリフト音を鳴らさない（1/60秒あたりの速さ）
    constexpr float DRIFT_MIN_TURN = 0.05f; ///< ハンドルをこれより切っていたら、曲がっているとみなす

    // ---- 音量の上げ下げの速さ（1秒あたり） ----
    constexpr float ACCEL_FADE_IN_PER_SEC = 3.0f;  ///< 踏んだらすぐ鳴る
    constexpr float ACCEL_FADE_OUT_PER_SEC = 2.0f; ///< 離したら少し余韻を残して消える
    constexpr float CURVE_FADE_IN_PER_SEC = 10.0f;
    constexpr float CURVE_FADE_OUT_PER_SEC = 6.0f;
    constexpr float STOP_FADE_PER_SEC = 5.0f;      ///< 操作できない間（カウントダウン中・ゴール後）は消していく

    // ---- いちばん大きい時の音量 ----
    constexpr float ACCEL_MAX_VOLUME = 0.6f; ///< 全体で大きすぎないように抑える
    constexpr float CURVE_MAX_VOLUME = 1.0f;

    // ---- 距離と向き（他車の音） ----
    constexpr float FULL_VOLUME_DISTANCE = 800.0f; ///< これより近ければ、自車と同じ大きさで聞こえる
    constexpr float SILENT_DISTANCE = 12000.0f;    ///< これより遠いと聞こえない
    constexpr float PAN_WIDTH = 0.8f;              ///< 真横でも、反対の耳から少し聞こえる（1 なら片耳だけになる）

    /// @brief アクセル音を鳴らす操作か
    inline bool IsAccelPressed(const CarInputState& input)
    {
        return input.accel > ACCEL_PRESSED;
    }

    /**
     * @brief ドリフト音を鳴らす走りか（サイドブレーキを引いて、ハンドルを切り、速さが出ている）
     * @param forwardSpeed 車体の向きに沿った速さ（1/60秒あたり。バック中は負）
     * @param input 操作
     */
    inline bool IsDrifting(float forwardSpeed, const CarInputState& input)
    {
        return (forwardSpeed > DRIFT_MIN_SPEED || forwardSpeed < -DRIFT_MIN_SPEED)
            && (input.turn > DRIFT_MIN_TURN || input.turn < -DRIFT_MIN_TURN)
            && input.handbrake;
    }

    /**
     * @brief 音量を、目標の側へ決まった速さで寄せる（0〜1 に収める）
     * @param current 今の音量
     * @param isOn 鳴らしたいか（true なら 1 へ、false なら 0 へ寄せる）
     * @param inPerSec 上げる速さ
     * @param outPerSec 下げる速さ
     * @param dt 経過時間（秒）
     */
    float Fade(float current, bool isOn, float inPerSec, float outPerSec, float dt);

    /// @brief 聞こえ方（距離による大きさと、左右の振り分け）
    struct Spatial
    {
        float volume = 0.0f; ///< 0〜1（距離だけで決まる）
        float pan = 0.0f;    ///< -1 が左、+1 が右
    };

    /**
     * @brief 聞いている車から見た、音の出ている車の聞こえ方
     * @details 近くは同じ大きさ、そこからは距離に反比例して小さくなり、SILENT_DISTANCE で 0 になる。
     *          左右は、聞いている車の右の向きと、音の方向の内積で決める
     * @param listenerX, listenerZ 聞いている車の位置
     * @param listenerYawDeg 聞いている車の向き（度）
     * @param sourceX, sourceZ 音の出ている車の位置
     */
    Spatial ComputeSpatial(float listenerX, float listenerZ, float listenerYawDeg, float sourceX, float sourceZ);

    /**
     * @brief 車体の向きに沿った速さ
     * @param velX, velZ 速度
     * @param yawDeg 向き（度）
     */
    float ForwardSpeed(float velX, float velZ, float yawDeg);
}
