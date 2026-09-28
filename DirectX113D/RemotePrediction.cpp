#include "RemotePrediction.h"
#include "NetworkPacket.h"
#include "MathUtility.h"
#include "FixedStepTimer.h"

#include <DirectXMath.h>
#include <algorithm>
#include <cmath>

namespace RemotePrediction
{
    RemoteMotion FromPacket(const PacketCarUpdate& packet)
    {
        RemoteMotion motion;
        motion.posX = packet.posX;
        motion.posY = packet.posY;
        motion.posZ = packet.posZ;
        motion.velX = packet.velX * FRAMES_PER_SEC;
        motion.velZ = packet.velZ * FRAMES_PER_SEC;
        motion.yawDeg = packet.rotY;

        // 操作は、送り手の CarPhysics に渡されたものと同じ形に戻す
        motion.input.accel = DecodeInputAxis(packet.accelInput);
        motion.input.turn = DecodeInputAxis(packet.turnInput);
        motion.input.handbrake = (packet.flags.isHandbrake == 1);
        motion.isOnRoad = (packet.flags.isOnRoad == 1);
        return motion;
    }

    bool IsRateIntervalValid(uint32_t intervalMs)
    {
        return intervalMs >= MIN_RATE_SAMPLE_MS && intervalMs <= MAX_RATE_SAMPLE_MS;
    }

    float EstimateYawRateDeg(float prevYawDeg, float newYawDeg, uint32_t intervalMs)
    {
        // 間隔が短すぎると誤差が大きく、空きすぎると途中の動きが分からないので求めない
        if (!IsRateIntervalValid(intervalMs)) return 0.0f;

        const float intervalSec = static_cast<float>(intervalMs) / 1000.0f;
        const float deltaDeg = MathUtility::ShortestAngleDeltaDeg(prevYawDeg, newYawDeg);
        return std::clamp(deltaDeg / intervalSec, -MAX_YAW_RATE_DEG, MAX_YAW_RATE_DEG);
    }

    float EstimateCourseRateDeg(const RemoteMotion& prev, const RemoteMotion& next, uint32_t intervalMs)
    {
        if (!IsRateIntervalValid(intervalMs)) return 0.0f;

        // 止まりかけだと、小さな揺れで速度の向きが大きく回ったことになってしまう
        if (std::hypot(prev.velX, prev.velZ) < MIN_COURSE_SPEED) return 0.0f;
        if (std::hypot(next.velX, next.velZ) < MIN_COURSE_SPEED) return 0.0f;

        // 速度の向きを、車の向きと同じ測り方の角度にする
        const float prevCourseDeg = DirectX::XMConvertToDegrees(std::atan2(prev.velX, prev.velZ));
        const float nextCourseDeg = DirectX::XMConvertToDegrees(std::atan2(next.velX, next.velZ));

        const float intervalSec = static_cast<float>(intervalMs) / 1000.0f;
        const float deltaDeg = MathUtility::ShortestAngleDeltaDeg(prevCourseDeg, nextCourseDeg);
        return std::clamp(deltaDeg / intervalSec, -MAX_YAW_RATE_DEG, MAX_YAW_RATE_DEG);
    }

    float ToPredictSec(float ageSec)
    {
        if (ageSec <= MAX_PREDICT_SEC) return ageSec;

        // 上限を超えたら、減速しながら少しだけ進めて止める（壁の向こうまで飛ばさない）
        const float overSec = ageSec - MAX_PREDICT_SEC;
        return MAX_PREDICT_SEC + GLIDE_SEC * (1.0f - std::exp(-overSec / GLIDE_SEC));
    }

    float ToSpeedScale(float ageSec)
    {
        if (ageSec <= MAX_PREDICT_SEC) return 1.0f;

        return std::exp(-(ageSec - MAX_PREDICT_SEC) / GLIDE_SEC);
    }

    RemoteMotion PredictLinear(const RemoteMotion& last, float ageSec)
    {
        const float predictSec = ToPredictSec(ageSec);
        const float speedScale = ToSpeedScale(ageSec);

        RemoteMotion predicted;
        predicted.posX = last.posX + last.velX * predictSec;
        predicted.posY = last.posY;
        predicted.posZ = last.posZ + last.velZ * predictSec;
        predicted.velX = last.velX * speedScale;
        predicted.velZ = last.velZ * speedScale;
        predicted.yawDeg = MathUtility::WrapDegrees(last.yawDeg + last.yawRateDeg * predictSec);
        predicted.yawRateDeg = last.yawRateDeg * speedScale;
        predicted.courseRateDeg = last.courseRateDeg * speedScale;
        return predicted;
    }

    RemoteMotion PredictArc(const RemoteMotion& last, float ageSec, float turnRateDeg)
    {
        const float predictSec = ToPredictSec(ageSec);
        const float speedScale = ToSpeedScale(ageSec);

        // 先読みする時間のあいだに、速度の向きを回す角度
        const float turnRateRad = DirectX::XMConvertToRadians(turnRateDeg);
        const float angle = turnRateRad * predictSec;
        const float sinAngle = std::sin(angle);
        const float cosAngle = std::cos(angle);

        // 一定の速さ ω で回る速度を時間 t まで足し合わせると、進む量は次の2つの係数で表せる
        //   straightPart = sin(ωt) / ω        （最初の速度の向きに進む量）
        //   sidePart     = (1 - cos(ωt)) / ω  （曲がる側へずれる量）
        // ω がほぼ 0 のときは割り算が不安定なので、直線と同じ値を使う
        float straightPart = predictSec;
        float sidePart = 0.0f;
        if (std::abs(turnRateRad) > 1.0e-4f)
        {
            straightPart = sinAngle / turnRateRad;
            sidePart = (1.0f - cosAngle) / turnRateRad;
        }

        // 向きが増える方向（+Z から +X へ）に回したときの、横方向は (vz, -vx)
        RemoteMotion predicted;
        predicted.posX = last.posX + last.velX * straightPart + last.velZ * sidePart;
        predicted.posY = last.posY;
        predicted.posZ = last.posZ + last.velZ * straightPart - last.velX * sidePart;

        // 速度も同じ角度だけ回す
        predicted.velX = (last.velX * cosAngle + last.velZ * sinAngle) * speedScale;
        predicted.velZ = (last.velZ * cosAngle - last.velX * sinAngle) * speedScale;

        predicted.yawDeg = MathUtility::WrapDegrees(last.yawDeg + last.yawRateDeg * predictSec);
        predicted.yawRateDeg = last.yawRateDeg * speedScale;
        predicted.courseRateDeg = last.courseRateDeg * speedScale;
        return predicted;
    }


    RemoteMotion PredictPhysics(const RemoteMotion& last, float ageSec, const CarPhysicsParams& params)
    {
        // これより短い残り時間は進めない（浮動小数の誤差で、ごく短いステップが増えないように）
        constexpr float MIN_STEP_SEC = 1.0e-5f;

        // 物理で進めるのは先読みの上限まで（その先は他の方式と同じく、減速しながら少しだけ進める）
        const float physicsSec = std::clamp(ageSec, 0.0f, MAX_PREDICT_SEC);

        // 届いた状態を、送り手の CarPhysics と同じ形（1/60秒あたりの速度）に戻す
        CarPhysicsState state;
        state.posX = last.posX;
        state.posZ = last.posZ;
        state.yawDeg = last.yawDeg;
        state.velX = last.velX / FRAMES_PER_SEC;
        state.velZ = last.velZ / FRAMES_PER_SEC;

        // 送り手と同じ刻みで進め、最後の半端な時間だけ短いステップにする
        // （1ステップ単位に丸めると、時間が進むたびに表示が1コマずつ飛んでしまう）
        float yawRateDeg = last.yawRateDeg;
        float remainingSec = physicsSec;
        while (remainingSec > MIN_STEP_SEC)
        {
            const float stepSec = (std::min)(remainingSec, FixedStepTimer::STEP_SEC);
            const float yawBeforeDeg = state.yawDeg;

            state = CarPhysics::Step(params, state, last.input, last.isOnRoad, stepSec);

            yawRateDeg = (state.yawDeg - yawBeforeDeg) / stepSec;
            remainingSec -= stepSec;
        }

        // 上限を超えた分は、物理で求めた速度のまま減速しながら少しだけ進める
        const float glideSec = ToPredictSec(ageSec) - physicsSec;
        const float speedScale = ToSpeedScale(ageSec);
        const float velX = state.velX * FRAMES_PER_SEC;
        const float velZ = state.velZ * FRAMES_PER_SEC;

        RemoteMotion predicted = last; // 高さ・操作・路面はそのまま引き継ぐ
        predicted.posX = state.posX + velX * glideSec;
        predicted.posZ = state.posZ + velZ * glideSec;
        predicted.velX = velX * speedScale;
        predicted.velZ = velZ * speedScale;
        predicted.yawDeg = MathUtility::WrapDegrees(state.yawDeg);
        predicted.yawRateDeg = yawRateDeg * speedScale;
        predicted.courseRateDeg = last.courseRateDeg * speedScale;
        return predicted;
    }

    RemoteMotion Predict(Mode mode, const RemoteMotion& last, float ageSec, const CarPhysicsParams& params)
    {
        switch (mode)
        {
        case Mode::Physics:
            // 最後の操作のまま自車と同じ物理で進める（計測では、前後と横を合わせたずれが円弧の約3割になった）
            return PredictPhysics(last, ageSec, params);

        case Mode::ArcCourse:
            // 進む向きの変化で回す（計測では、ドリフト中の横のずれが直線の約1/4になった）
            return PredictArc(last, ageSec, last.courseRateDeg);

        case Mode::Linear:
        default:
            return PredictLinear(last, ageSec);
        }
    }
}