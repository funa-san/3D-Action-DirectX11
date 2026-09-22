/**
 * @file RemotePrediction.h
 * @brief 他車の先読み（届いた状態から今の動きを求める計算）
 * @details 描画から切り離した計算だけの関数群。NetworkCarと誤差の計測で同じ計算を使う
 */
#pragma once
#include <cstdint>

struct PacketCarUpdate;

/// @brief 位置・速度・向きをまとめた動き
struct RemoteMotion
{
    float posX = 0.0f, posY = 0.0f, posZ = 0.0f;
    float velX = 0.0f, velZ = 0.0f; ///< 秒速
    float yawDeg = 0.0f;            ///< 向き（度）
    float yawRateDeg = 0.0f;        ///< 旋回速度（度/秒）
};

namespace RemotePrediction
{
    constexpr float FRAMES_PER_SEC = 60.0f;      ///< 1/60秒あたりの速度を秒あたりに直す係数
    constexpr float MAX_PREDICT_SEC = 0.3f;      ///< 先読みする上限
    constexpr float GLIDE_SEC = 0.2f;            ///< 上限を超えた後に惰性で進む時間の目安
    constexpr float MAX_YAW_RATE_DEG = 540.0f;   ///< 旋回速度の上限（度/秒）
    constexpr uint32_t MIN_RATE_SAMPLE_MS = 10;  ///< 変化の速さを求めるのに必要な送信間隔
    constexpr uint32_t MAX_RATE_SAMPLE_MS = 500; ///< これより空いたら変化の速さは求めない

    /**
     * @brief パケットから動きを取り出す（旋回速度は含まない）
     * @param packet 届いたパケット
     * @return 速度を秒あたりに直した動き
     */
    RemoteMotion FromPacket(const PacketCarUpdate& packet);

    /**
     * @brief 変化の速さを求めてよい送信間隔か
     * @param intervalMs 2つのパケットの送信時刻の差
     */
    bool IsRateIntervalValid(uint32_t intervalMs);

    /**
     * @brief 2つのパケットの向きの差から旋回速度を求める
     * @param prevYawDeg 前のパケットの向き
     * @param newYawDeg 新しいパケットの向き
     * @param intervalMs 送信時刻の差
     * @return 度/秒（送信間隔が使えなければ 0）
     */
    float EstimateYawRateDeg(float prevYawDeg, float newYawDeg, uint32_t intervalMs);

    /**
     * @brief 先読みに使う時間（上限を超えたら減速しながら少しだけ進めて止める）
     * @param ageSec 送信されてから今までの時間
     */
    float ToPredictSec(float ageSec);

    /**
     * @brief 先読みの上限を超えた後の減速率
     * @param ageSec 送信されてから今までの時間
     */
    float ToSpeedScale(float ageSec);

    /**
     * @brief 最後に届いた動きを、速度のまま直線に先読みする
     * @param last 最後に届いた動き
     * @param ageSec 送信されてから今までの時間
     * @return 「今」の動き
     */
    RemoteMotion PredictLinear(const RemoteMotion& last, float ageSec);
}