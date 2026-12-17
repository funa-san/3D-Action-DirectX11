#include <cmath>
#include <algorithm>

#include "Engine/Utility/MathUtility.h"

namespace MathUtility
{
    /**
     * @brief 点と線分の最短距離を計算する
     * * 空間上の点と、2点からなる線分との最も近い距離を計算します
     * 高さ（Y軸）は無視され、上から見下ろした2D平面上での距離を返します
     * * @param p 距離を測りたい対象の点
     * @param a 線分の始点
     * @param b 線分の終点
     * @return float 点と線分の最短距離
     */
    float GetDistanceToSegmentXZ(DirectX::XMFLOAT3 p, DirectX::XMFLOAT3 a, DirectX::XMFLOAT3 b)
    {
        float abx = b.x - a.x;
        float abz = b.z - a.z;
        float apx = p.x - a.x;
        float apz = p.z - a.z;

        float ab2 = abx * abx + abz * abz;
        if (ab2 == 0.0f) return std::sqrt(apx * apx + apz * apz);

        float t = (apx * abx + apz * abz) / ab2;
        t = std::max(0.0f, std::min(1.0f, t));

        float closestX = a.x + t * abx;
        float closestZ = a.z + t * abz;

        float dx = p.x - closestX;
        float dz = p.z - closestZ;

        return std::sqrt(dx * dx + dz * dz);
    }
}

float MathUtility::FrameRateIndependentLerp(float factor, float dt)
{
    if (factor <= 0.0f) return 0.0f;
    if (factor >= 1.0f) return 1.0f;
    return 1.0f - std::pow(1.0f - factor, dt * 60.0f);
}

float MathUtility::ShortestAngleDeltaDeg(float from, float to)
{
    float diff = std::fmod(to - from + 180.0f, 360.0f);
    if (diff < 0.0f) diff += 360.0f;
    return diff - 180.0f;
}

float MathUtility::WrapDegrees(float degrees)
{
    float wrapped = std::fmod(degrees, 360.0f);
    if (wrapped < 0.0f) wrapped += 360.0f;
    return wrapped;
}

TransformData MathUtility::LerpTransform(const TransformData& from, const TransformData& to, float t)
{
    TransformData result;
    result.posX = std::lerp(from.posX, to.posX, t);
    result.posY = std::lerp(from.posY, to.posY, t);
    result.posZ = std::lerp(from.posZ, to.posZ, t);
    result.rotX = std::lerp(from.rotX, to.rotX, t);
    result.rotY = std::lerp(from.rotY, to.rotY, t);
    result.rotZ = std::lerp(from.rotZ, to.rotZ, t);
    result.scale = std::lerp(from.scale, to.scale, t);
    return result;
}
