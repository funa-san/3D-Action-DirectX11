/**
 * @file CourseRoad.h
 * @brief コースの道の形（サーバーが「その位置は道の上か」を自分で決めるのに使う）
 * @details
 * 車は「道の上か（isOnRoad）」を申告し、外ならダートで減速する。申告を信じると「ダートでも道の上と言い張る」ずるが通るので、
 * サーバーも道の形を知り、位置から自分で決める。
 *
 * - 制御点は Asset/Config/map.json の roadPoints と同じ値（DriftTests で一致を確かめる。コースを変えたら、ここも直す）
 * - 中心線の作り方は、ゲームの RoadMeshGenerator::Generate（Catmull-Rom、1区間 10 分割、両端の点を重ねる）と同じ
 * - 道の判定は、ゲームの StageManager::IsOnRoad と同じ（中心線の区間までの距離が、道の半分の幅 ＋ 縁石 より近い）
 * ヘッダーだけにしてあるので、サーバー（VS と WSL の g++）とゲームの両方で、プロジェクトに何も足さずに読める
 */
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace CourseRoad
{
    /// @brief 道の点（高さは使わない）
    struct RoadPoint
    {
        float x;
        float z;
    };

    /// @brief 制御点（map.json の roadPoints の x と z。最後の点は最初の点と同じで、輪になる）
    constexpr std::array<RoadPoint, 12> CONTROL_POINTS = { {
        {  -5132.0f,      0.0f },
        {   5000.0f,      0.0f },
        {  10000.0f,  -1700.0f },
        {  14000.0f,  -5500.0f },
        {  14000.0f, -10000.0f },
        {  10000.0f, -14500.0f },
        {  -5000.0f, -14500.0f },
        { -10000.0f, -10000.0f },
        { -11018.0f,  -5500.0f },
        { -10934.0f,  -2530.0f },
        {  -8494.736328125f, 0.0f },
        {  -5132.0f,      0.0f },
    } };

    constexpr int SEGMENTS_PER_CURVE = 10;      ///< 制御点の間を何分割するか（ゲームの道の作り方と同じ）
    constexpr float ROAD_HALF_WIDTH = 2000.0f;  ///< 道の半分の幅（ゲームは 4000 の幅で作る）
    constexpr float KERB_WIDTH = 150.0f;        ///< 外側の縁石の幅（縁石の上はダートにしない）
    constexpr float ON_ROAD_DISTANCE = ROAD_HALF_WIDTH + KERB_WIDTH; ///< 中心線からこれより近ければ道の上

    /**
     * @brief 中心線を作る（RoadMeshGenerator::Generate と同じ点の列）
     * @param controlPoints 制御点
     */
    inline std::vector<RoadPoint> BuildCenterLine(const std::array<RoadPoint, 12>& controlPoints = CONTROL_POINTS)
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

    /// @brief 公式のコースの中心線（初めて使う時に1回だけ作る）
    inline const std::vector<RoadPoint>& OfficialCenterLine()
    {
        static const std::vector<RoadPoint> line = BuildCenterLine();
        return line;
    }

    /**
     * @brief 中心線までの距離（いちばん近い区間まで。MathUtility::GetDistanceToSegmentXZ と同じ式）
     * @param line 中心線（2点以上）
     * @param x, z 位置
     */
    inline float DistanceToCenterLine(const std::vector<RoadPoint>& line, float x, float z)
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

    /// @brief 公式のコースで、その位置は道の上か
    inline bool IsOnOfficialRoad(float x, float z)
    {
        return DistanceToCenterLine(OfficialCenterLine(), x, z) < ON_ROAD_DISTANCE;
    }

    /**
     * @brief 道の形のハッシュ（入室の時に送り、サーバーの道の形と同じかを確かめる）
     * @details 制御点の x と z のビット列を、並び順どおりに FNV-1a でまとめる。
     *          サーバーは公式の道の形で「道の上か」を決めるので、コースを変えた人は、ダートの判定がずれて疑われてしまう。入口で断る
     * @param points 制御点
     * @param count 制御点の数
     */
    inline uint32_t HashPoints(const RoadPoint* points, size_t count)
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

    /// @brief 公式のコースのハッシュ
    inline uint32_t OfficialHash()
    {
        return HashPoints(CONTROL_POINTS.data(), CONTROL_POINTS.size());
    }
}
