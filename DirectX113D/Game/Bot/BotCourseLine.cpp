#include "Game/Bot/BotCourseLine.h"

#include <algorithm>
#include <cmath>

BotCourseLine::BotCourseLine(std::vector<DirectX::XMFLOAT3> points, int goalIndex, const std::array<BotStartPose, MAX_RACE_PLAYERS>& starts)
    : m_points(std::move(points)), m_goalIndex(goalIndex), m_starts(starts)
{
    // 点 0 から各点までの道のり（最後の点から点 0 へ戻る区間も入れて、1周にする）
    const int count = GetPointCount();
    m_pointDistances.assign(static_cast<size_t>(count) + 1, 0.0f);
    for (int i = 0; i < count; ++i)
    {
        const DirectX::XMFLOAT3& a = m_points[i];
        const DirectX::XMFLOAT3& b = m_points[(i + 1) % count];
        m_pointDistances[i + 1] = m_pointDistances[i] + std::hypot(b.x - a.x, b.z - a.z);
    }
    m_lapLength = m_pointDistances.back();
}

float BotCourseLine::GetDistanceFromGoal(float x, float z, int hint, int range) const
{
    if (!IsValid() || m_lapLength <= 0.0f) return 0.0f;

    // 点の番号での位置を、道のりに直す（区間の中は長さの割合で）
    const int count = GetPointCount();
    const float absoluteIndex = std::fmod(GetIndexFromGoal(x, z, hint, range) + static_cast<float>(((m_goalIndex % count) + count) % count),
        static_cast<float>(count));
    const int segment = (std::min)(static_cast<int>(absoluteIndex), count - 1);
    const float t = absoluteIndex - static_cast<float>(segment);
    const float distance = m_pointDistances[segment] + (m_pointDistances[segment + 1] - m_pointDistances[segment]) * t;

    const float goalDistance = m_pointDistances[((m_goalIndex % count) + count) % count];
    float fromGoal = distance - goalDistance;
    if (fromGoal < 0.0f) fromGoal += m_lapLength;
    return fromGoal;
}

const BotStartPose& BotCourseLine::GetStartPose(int gridIndex) const
{
    return m_starts[std::clamp(gridIndex, 0, GRID_COUNT - 1)];
}

const DirectX::XMFLOAT3& BotCourseLine::PointAt(int index) const
{
    const int count = GetPointCount();
    return m_points[((index % count) + count) % count];
}

DirectX::XMFLOAT2 BotCourseLine::DirectionAt(int index) const
{
    const DirectX::XMFLOAT3& a = PointAt(index);
    const DirectX::XMFLOAT3& b = PointAt(index + 1);
    const float dx = b.x - a.x;
    const float dz = b.z - a.z;
    const float length = std::hypot(dx, dz);
    if (length < 0.0001f) return { 0.0f, 1.0f };
    return { dx / length, dz / length };
}

int BotCourseLine::FindClosestIndex(float x, float z, int hint, int range) const
{
    if (!IsValid()) return 0;

    const int count = GetPointCount();
    int first = 0;
    int last = count - 1;
    if (hint >= 0)
    {
        first = hint - range;
        last = hint + range;
    }

    int best = 0;
    float bestDistSq = 1.0e30f;
    for (int i = first; i <= last; ++i)
    {
        const int index = ((i % count) + count) % count;
        const float dx = x - m_points[index].x;
        const float dz = z - m_points[index].z;
        const float distSq = dx * dx + dz * dz;
        if (distSq < bestDistSq)
        {
            bestDistSq = distSq;
            best = index;
        }
    }
    return best;
}

float BotCourseLine::GetIndexFromGoal(float x, float z, int hint, int range) const
{
    if (!IsValid()) return 0.0f;

    const int count = GetPointCount();
    int first = 0;
    int last = count - 1;
    if (hint >= 0)
    {
        first = hint - range;
        last = hint + range;
    }

    // 近い区間へ垂線を下ろし、その区間の番号＋区間の中の割合を、点の番号での位置にする
    float bestDistSq = 1.0e30f;
    float bestIndex = 0.0f;
    for (int i = first; i <= last; ++i)
    {
        const int index = ((i % count) + count) % count;
        const DirectX::XMFLOAT3& a = m_points[index];
        const DirectX::XMFLOAT3& b = PointAt(index + 1);
        const float dx = b.x - a.x;
        const float dz = b.z - a.z;
        const float lengthSq = dx * dx + dz * dz;
        if (lengthSq < 0.0001f) continue;

        const float t = std::clamp(((x - a.x) * dx + (z - a.z) * dz) / lengthSq, 0.0f, 1.0f);
        const float px = a.x + dx * t;
        const float pz = a.z + dz * t;
        const float distSq = (x - px) * (x - px) + (z - pz) * (z - pz);
        if (distSq < bestDistSq)
        {
            bestDistSq = distSq;
            bestIndex = static_cast<float>(index) + t;
        }
    }

    // ゴールの点からの距離にする（RaceManager::GetRelativeProgress と同じ）
    float fromGoal = bestIndex - static_cast<float>(m_goalIndex);
    if (fromGoal < 0.0f) fromGoal += static_cast<float>(count);
    if (fromGoal >= static_cast<float>(count)) fromGoal -= static_cast<float>(count);
    return fromGoal;
}

float BotCourseLine::GetLateralOffset(float x, float z, int index) const
{
    if (!IsValid()) return 0.0f;

    // 一番近い点の前後の2区間へ垂線を下ろし、近い方の区間からの距離にする。
    // 大きさは StageManager::IsOnRoad と同じ物差し（区間までの距離）なので、「道の端まであとどれだけか」をそのまま比べられる。
    // （点の向きだけで測ると、カーブの外側で、点の手前にいる時に端までの距離を短く見積もる）
    float bestDistance = 1.0e30f;
    float bestSigned = 0.0f;
    for (int segment = index - 1; segment <= index; ++segment)
    {
        const DirectX::XMFLOAT3& a = PointAt(segment);
        const DirectX::XMFLOAT3& b = PointAt(segment + 1);
        const float dx = b.x - a.x;
        const float dz = b.z - a.z;
        const float lengthSq = dx * dx + dz * dz;
        if (lengthSq < 0.0001f) continue;

        const float t = std::clamp(((x - a.x) * dx + (z - a.z) * dz) / lengthSq, 0.0f, 1.0f);
        const float px = a.x + dx * t;
        const float pz = a.z + dz * t;
        const float distance = std::hypot(x - px, z - pz);
        if (distance >= bestDistance) continue;

        // 進む向きの左が正（ItemBoxField と同じ向き：前が +Z なら左は −X）
        const float side = (x - a.x) * (-dz) + (z - a.z) * dx;
        bestDistance = distance;
        bestSigned = (side >= 0.0f) ? distance : -distance;
    }
    return bestSigned;
}

void BotCourseLine::WalkAhead(int index, float distance, int& outSegment, float& outT) const
{
    // 区間の長さを足していき、distance に届いた区間の中で止まる（1周より先へは行かない）
    const int count = GetPointCount();
    float remaining = (std::max)(distance, 0.0f);
    for (int step = 0; step < count; ++step)
    {
        const DirectX::XMFLOAT3& a = PointAt(index + step);
        const DirectX::XMFLOAT3& b = PointAt(index + step + 1);
        const float length = std::hypot(b.x - a.x, b.z - a.z);
        if (length > 0.0001f && remaining <= length)
        {
            outSegment = index + step;
            outT = remaining / length;
            return;
        }
        remaining -= length;
    }
    outSegment = index;
    outT = 0.0f;
}

DirectX::XMFLOAT2 BotCourseLine::FindPointAhead(int index, float distance, float lateral) const
{
    if (!IsValid()) return { 0.0f, 0.0f };

    int segment = index;
    float t = 0.0f;
    WalkAhead(index, distance, segment, t);

    const DirectX::XMFLOAT3& a = PointAt(segment);
    const DirectX::XMFLOAT3& b = PointAt(segment + 1);
    const DirectX::XMFLOAT2 dir = DirectionAt(segment);
    return {
        a.x + (b.x - a.x) * t - dir.y * lateral,
        a.z + (b.z - a.z) * t + dir.x * lateral };
}

DirectX::XMFLOAT2 BotCourseLine::FindDirectionAhead(int index, float distance) const
{
    if (!IsValid()) return { 0.0f, 1.0f };

    int segment = index;
    float t = 0.0f;
    WalkAhead(index, distance, segment, t);
    return DirectionAt(segment);
}
