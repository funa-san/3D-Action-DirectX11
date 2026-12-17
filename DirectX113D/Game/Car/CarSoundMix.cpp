#include "Game/Car/CarSoundMix.h"

#include <algorithm>
#include <cmath>

namespace CarSoundMix
{
    namespace
    {
        constexpr float DEG_TO_RAD = 3.14159265358979f / 180.0f;
    }

    float Fade(float current, bool isOn, float inPerSec, float outPerSec, float dt)
    {
        const float next = current + dt * (isOn ? inPerSec : -outPerSec);
        return std::clamp(next, 0.0f, 1.0f);
    }

    Spatial ComputeSpatial(float listenerX, float listenerZ, float listenerYawDeg, float sourceX, float sourceZ)
    {
        const float dx = sourceX - listenerX;
        const float dz = sourceZ - listenerZ;
        const float distance = std::sqrt(dx * dx + dz * dz);

        Spatial spatial;
        if (distance >= SILENT_DISTANCE) return spatial;

        // 近くは同じ大きさ。そこからは距離に反比例して小さくし、遠くの端で 0 になるように少しずつ絞る
        // （反比例だけだと遠くでも 0 にならず、コースの反対側の車まで小さく聞こえ続けるため）
        const float inverse = (distance <= FULL_VOLUME_DISTANCE) ? 1.0f : FULL_VOLUME_DISTANCE / distance;
        const float edge = 1.0f - std::max(0.0f, distance - FULL_VOLUME_DISTANCE) / (SILENT_DISTANCE - FULL_VOLUME_DISTANCE);
        spatial.volume = std::clamp(inverse * edge, 0.0f, 1.0f);

        // 重なるほど近ければ、左右には振らない（向きが決まらない）
        if (distance < 1.0f) return spatial;

        const float rad = listenerYawDeg * DEG_TO_RAD;
        const float rightX = -std::cos(rad);
        const float rightZ = std::sin(rad);
        const float side = (dx * rightX + dz * rightZ) / distance;
        spatial.pan = std::clamp(side, -1.0f, 1.0f) * PAN_WIDTH;
        return spatial;
    }

    float ForwardSpeed(float velX, float velZ, float yawDeg)
    {
        const float rad = yawDeg * DEG_TO_RAD;
        return velX * -std::sin(rad) + velZ * -std::cos(rad);
    }
}

bool CarSoundMix::IsAccelPressed(const CarInputState& input)
{
    return input.accel > ACCEL_PRESSED;
}

bool CarSoundMix::IsDrifting(float forwardSpeed, const CarInputState& input)
{
    return (forwardSpeed > DRIFT_MIN_SPEED || forwardSpeed < -DRIFT_MIN_SPEED)
        && (input.turn > DRIFT_MIN_TURN || input.turn < -DRIFT_MIN_TURN)
        && input.handbrake;
}
