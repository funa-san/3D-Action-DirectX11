/**
 * @file RemotePrediction.h
 * @brief 他車の先読み（届いた状態から「今」の動きを求める計算）
* @details 描画から切り離した計算だけの関数群。表示（RemoteCarDrive）と誤差の計測で同じ計算を使う
 */
#pragma once
#include <cstdint>
#include "ICarInput.h"
#include "CarPhysics.h"

struct PacketCarUpdate;

/// @brief 位置・速度・向きと、その時の操作をまとめた動き
struct RemoteMotion
{
    float posX = 0.0f, posY = 0.0f, posZ = 0.0f;
    float velX = 0.0f, velZ = 0.0f; ///< 秒速
    float yawDeg = 0.0f;            ///< 車の向き（度）
    float yawRateDeg = 0.0f;        ///< 車の向きが変わる速さ（度/秒）
    float courseRateDeg = 0.0f;     ///< 進む向き（速度の向き）が変わる速さ（度/秒）

    CarInputState input;            ///< この状態を計算したときの操作（先読みの間も続くとみなす）
    bool isOnRoad = true;           ///< 道路上か
};

namespace RemotePrediction
{
    constexpr float FRAMES_PER_SEC = 60.0f;      ///< 1/60秒あたりの速度を秒あたりに直す係数
    constexpr float MAX_PREDICT_SEC = 0.3f;      ///< 先読みする上限
    constexpr float GLIDE_SEC = 0.2f;            ///< 上限を超えた後に惰性で進む時間の目安
    constexpr float MAX_YAW_RATE_DEG = 540.0f;   ///< 旋回速度の上限（度/秒）
    constexpr uint32_t MIN_RATE_SAMPLE_MS = 10;  ///< 変化の速さを求めるのに必要な送信間隔
    constexpr uint32_t MAX_RATE_SAMPLE_MS = 500; ///< これより空いたら変化の速さは求めない
    constexpr float MIN_COURSE_SPEED = 100.0f;   ///< これより遅いと速度の向きが定まらないので、進む向きの変化は求めない

    /// @brief 表示に使う先読みの方式
    enum class Mode
    {
        Linear,    ///< 速度のまま直線に進める
        ArcCourse, ///< 進む向きが変わる速さで、速度の向きを回しながら進める
        Physics,   ///< 最後に届いた操作が続くとみなし、自車と同じ物理で進める
    };

    /**
     * @brief パケットから動きと操作を取り出す（向きが変わる速さは含まない）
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
     * @brief 2つのパケットの向きの差から、車の向きが変わる速さを求める
     * @param prevYawDeg 前のパケットの向き
     * @param newYawDeg 新しいパケットの向き
     * @param intervalMs 送信時刻の差
     * @return 度/秒（送信間隔が使えなければ 0）
     */
    float EstimateYawRateDeg(float prevYawDeg, float newYawDeg, uint32_t intervalMs);

    /**
     * @brief 2つの状態の速度の向きの差から、進む向きが変わる速さを求める
     * @details ドリフト中は車の向きと進む向きがずれるので、曲がる道筋はこちらで決まる
     * @param prev 前の状態
     * @param next 新しい状態
     * @param intervalMs 送信時刻の差
     * @return 度/秒（遅すぎる・送信間隔が使えない場合は 0）
     */
    float EstimateCourseRateDeg(const RemoteMotion& prev, const RemoteMotion& next, uint32_t intervalMs);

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

    /**
     * @brief 速度の向きを一定の速さで回しながら先読みする（円弧）
     * @param last 最後に届いた動き
     * @param ageSec 送信されてから今までの時間
     * @param turnRateDeg 速度の向きを回す速さ（度/秒）
     * @return 「今」の動き
     */
    RemoteMotion PredictArc(const RemoteMotion& last, float ageSec, float turnRateDeg);

    /**
     * @brief 最後に届いた操作が続くとみなし、自車と同じ物理で先読みする
     * @details アクセルを離した後の減速や、横滑りの減り方まで再現できる。操作が変わった直後は外れる
     * @param last 最後に届いた動きと操作
     * @param ageSec 送信されてから今までの時間
     * @param params 車の性能（car_physics.json）
     * @return 「今」の動き
     */
    RemoteMotion PredictPhysics(const RemoteMotion& last, float ageSec, const CarPhysicsParams& params);

    /**
     * @brief 指定した方式で先読みする（表示はこれを使う）
     * @param mode 方式
     * @param last 最後に届いた動き
     * @param ageSec 送信されてから今までの時間
     * @param params 車の性能（Physics の時だけ使う）
     * @return 「今」の動き
     */
    RemoteMotion Predict(Mode mode, const RemoteMotion& last, float ageSec, const CarPhysicsParams& params);
}