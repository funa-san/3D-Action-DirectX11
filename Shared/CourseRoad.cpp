#include "CourseRoad.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace CourseRoad
{
    std::vector<RoadPoint> BuildCenterLine(const std::array<RoadPoint, CONTROL_POINT_COUNT>& controlPoints)
    {
        // 両端の点を1つずつ重ねる（端の区間も Catmull-Rom で描けるように）
        std::vector<RoadPoint> pts(controlPoints.begin(), controlPoints.end());
        pts.insert(pts.begin(), pts.front());
        pts.push_back(pts.back());

        const auto catmullRom = [&pts](int i, float t)
            {
                const RoadPoint& p0 = pts[i - 1];
                const RoadPoint& p1 = pts[i];
                const RoadPoint& p2 = pts[i + 1];
                const RoadPoint& p3 = pts[i + 2];
                const float t2 = t * t;
                const float t3 = t2 * t;
                const auto axis = [t, t2, t3](float a0, float a1, float a2, float a3)
                    {
                        return 0.5f * ((2.0f * a1) + (-a0 + a2) * t + (2.0f * a0 - 5.0f * a1 + 4.0f * a2 - a3) * t2
                            + (-a0 + 3.0f * a1 - 3.0f * a2 + a3) * t3);
                    };
                return RoadPoint{ axis(p0.x, p1.x, p2.x, p3.x), axis(p0.z, p1.z, p2.z, p3.z) };
            };

        std::vector<RoadPoint> center;
        const int lastCurve = static_cast<int>(pts.size()) - 3;
        for (int i = 1; i <= lastCurve; ++i)
        {
            for (int j = 0; j <= SEGMENTS_PER_CURVE; ++j)
            {
                // 区間の終わりの点は次の区間の始まりと同じなので、最後の区間だけ入れる
                if (j == SEGMENTS_PER_CURVE && i != lastCurve) continue;
                center.push_back(catmullRom(i, static_cast<float>(j) / SEGMENTS_PER_CURVE));
            }
        }
        return center;
    }

    const std::vector<RoadPoint>& OfficialCenterLine()
    {
        static const std::vector<RoadPoint> line = BuildCenterLine();
        return line;
    }

    float DistanceToCenterLine(const std::vector<RoadPoint>& line, float x, float z)
    {
        float best = 1.0e30f;
        for (size_t i = 0; i + 1 < line.size(); ++i)
        {
            const RoadPoint& a = line[i];
            const RoadPoint& b = line[i + 1];
            const float abx = b.x - a.x, abz = b.z - a.z;
            const float apx = x - a.x, apz = z - a.z;
            const float ab2 = abx * abx + abz * abz;
            const float t = (ab2 > 0.0f) ? (std::max)(0.0f, (std::min)(1.0f, (apx * abx + apz * abz) / ab2)) : 0.0f;
            const float dx = x - (a.x + t * abx);
            const float dz = z - (a.z + t * abz);
            best = (std::min)(best, dx * dx + dz * dz);
        }
        return std::sqrt(best);
    }

    bool IsOnOfficialRoad(float x, float z)
    {
        return DistanceToCenterLine(OfficialCenterLine(), x, z) < ON_ROAD_DISTANCE;
    }

    uint32_t HashPoints(const RoadPoint* points, size_t count)
    {
        uint32_t hash = 2166136261u;
        const auto mix = [&hash](float value)
            {
                uint32_t bits;
                std::memcpy(&bits, &value, sizeof(bits));
                for (int i = 0; i < 4; ++i)
                {
                    hash ^= (bits >> (i * 8)) & 0xFFu;
                    hash *= 16777619u;
                }
            };
        for (size_t i = 0; i < count; ++i)
        {
            mix(points[i].x);
            mix(points[i].z);
        }
        return hash;
    }

    uint32_t OfficialHash()
    {
        return HashPoints(CONTROL_POINTS.data(), CONTROL_POINTS.size());
    }
}
