#include "Support/FakeRaceCourse.h"

DirectX::XMFLOAT3 FakeRaceCourse::GetCenterPoint(int index) const
{
    const int wrapped = ((index % POINT_COUNT) + POINT_COUNT) % POINT_COUNT;
    return { static_cast<float>(wrapped), 0.0f, 5.0f };
}

float FakeRaceCourse::FindProgress(const DirectX::XMFLOAT3& pos, int) const
{
    float progress = std::fmod(pos.x, static_cast<float>(POINT_COUNT));
    if (progress < 0.0f) progress += static_cast<float>(POINT_COUNT);
    return progress;
}

int FakeRaceCourse::FindClosestPoint(const DirectX::XMFLOAT3& pos, int hintIndex) const
{
    return static_cast<int>(std::floor(FindProgress(pos, hintIndex))) % POINT_COUNT;
}
