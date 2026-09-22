#include "RemotePrediction.h"
#include "NetworkPacket.h"
#include "MathUtility.h"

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
        return predicted;
    }
}