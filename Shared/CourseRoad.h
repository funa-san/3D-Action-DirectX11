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
 * 処理は CourseRoad.cpp。サーバー（VS と CMake）とゲームの両方のプロジェクトでビルドする
 */
#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace CourseRoad
{
    /// @brief 道の点（高さは使わない）
    struct RoadPoint
    {
        float x;
        float z;
    };

    constexpr size_t CONTROL_POINT_COUNT = 42; ///< 制御点の数

    /// @brief 制御点（map.json の roadPoints の x と z。最後の点は最初の点と同じで、輪になる）
    /// @details M字のコース。スタートの直線を +X へ走り、右の山・真ん中の谷・左の山を通って戻る（x = -66 を軸に左右対称）
    constexpr std::array<RoadPoint, CONTROL_POINT_COUNT> CONTROL_POINTS = { {
        // スタートの直線
        {  -5132.0f,     0.0f }, {   5000.0f,     0.0f }, {   6959.0f,     0.0f }, {   8918.0f,     0.0f },
        // ① 右下の角（左）と右の脚
        {  10640.0f,   343.0f }, {  12100.0f,  1318.0f }, {  13076.0f,  2778.0f }, {  13418.0f,  4500.0f },
        {  13418.0f,  6500.0f }, {  13418.0f,  8500.0f }, {  13418.0f, 10500.0f },
        // ② 右の山のヘアピン（左）
        {  13025.0f, 12275.0f }, {  11918.0f, 13717.0f }, {  10305.0f, 14557.0f }, {   8489.0f, 14636.0f },
        {   6809.0f, 13940.0f }, {   5581.0f, 12600.0f }, {   4706.0f, 11084.0f }, {   3831.0f,  9569.0f },
        // ③ 真ん中の谷（右）
        {   2827.0f,  8372.0f }, {   1473.0f,  7590.0f }, {    -66.0f,  7319.0f }, {  -1605.0f,  7590.0f },
        {  -2959.0f,  8372.0f },
        // ④ 左の山のヘアピン（左）
        {  -3963.0f,  9569.0f }, {  -4838.0f, 11084.0f }, {  -5713.0f, 12600.0f }, {  -6941.0f, 13940.0f },
        {  -8621.0f, 14636.0f }, { -10437.0f, 14557.0f }, { -12050.0f, 13717.0f }, { -13157.0f, 12275.0f },
        // 左の脚と ⑤ 左下の角（左）
        { -13550.0f, 10500.0f }, { -13550.0f,  8500.0f }, { -13550.0f,  6500.0f }, { -13550.0f,  4500.0f },
        { -13208.0f,  2778.0f }, { -12232.0f,  1318.0f }, { -10772.0f,   343.0f },
        // スタートの直線へ戻る
        {  -9050.0f,     0.0f }, {  -7091.0f,     0.0f }, {  -5132.0f,     0.0f },
    } };

    constexpr int SEGMENTS_PER_CURVE = 10;      ///< 制御点の間を何分割するか（ゲームの道の作り方と同じ）
    constexpr float ROAD_HALF_WIDTH = 2000.0f;  ///< 道の半分の幅（ゲームは 4000 の幅で作る）
    constexpr float KERB_WIDTH = 150.0f;        ///< 外側の縁石の幅（縁石の上はダートにしない）
    constexpr float ON_ROAD_DISTANCE = ROAD_HALF_WIDTH + KERB_WIDTH; ///< 中心線からこれより近ければ道の上

    /**
     * @brief 中心線を作る（RoadMeshGenerator::Generate と同じ点の列）
     * @param controlPoints 制御点
     */
    std::vector<RoadPoint> BuildCenterLine(const std::array<RoadPoint, CONTROL_POINT_COUNT>& controlPoints = CONTROL_POINTS);

    /// @brief 公式のコースの中心線（初めて使う時に1回だけ作る）
    const std::vector<RoadPoint>& OfficialCenterLine();

    /**
     * @brief 中心線までの距離（いちばん近い区間まで。MathUtility::GetDistanceToSegmentXZ と同じ式）
     * @param line 中心線（2点以上）
     * @param x, z 位置
     */
    float DistanceToCenterLine(const std::vector<RoadPoint>& line, float x, float z);

    /// @brief 公式のコースで、その位置は道の上か
    bool IsOnOfficialRoad(float x, float z);

    /**
     * @brief 道の形のハッシュ（入室の時に送り、サーバーの道の形と同じかを確かめる）
     * @details 制御点の x と z のビット列を、並び順どおりに FNV-1a でまとめる。
     *          サーバーは公式の道の形で「道の上か」を決めるので、コースを変えた人は、ダートの判定がずれて疑われてしまう。入口で断る
     * @param points 制御点
     * @param count 制御点の数
     */
    uint32_t HashPoints(const RoadPoint* points, size_t count);

    /// @brief 公式のコースのハッシュ
    uint32_t OfficialHash();
}
