#include "Game/Race/StartCameraWork.h"

#include <algorithm>
#include <cmath>

using namespace DirectX;

namespace
{
    // ---- カット1（横に流す） ----
    constexpr float DOLLY_SIDE = 380.0f;       ///< 車の左へ離す距離（斜めに並んだ車の間を通っても当たらない距離）
    constexpr float DOLLY_HEIGHT = 85.0f;      ///< カメラの高さ
    constexpr float DOLLY_LOOK_HEIGHT = 40.0f; ///< 見る高さ
    constexpr float DOLLY_LEAD_OFFSET = 350.0f; ///< 先頭の車を、並びに沿ってこれだけ通り過ぎた所から始める
    constexpr float DOLLY_ALONE_OFFSET = 1200.0f; ///< 前に車がいない時は、自分の車のこれだけ前から始める

    // ---- カット2（正面から後ろへ回り込む） ----
    constexpr float ORBIT_START_DEG = -165.0f;  ///< 始まりの角度（真後ろが 0、右が -90、正面が -180）
    constexpr float ORBIT_DISTANCE = 430.0f;    ///< 回っている間の距離
    constexpr float ORBIT_HEIGHT = 80.0f;       ///< 回っている間の高さ
    constexpr float ORBIT_LOOK_HEIGHT = 45.0f;  ///< 回っている間に見る高さ
    constexpr float ORBIT_SETTLE_RATIO = 0.65f; ///< この割合を過ぎたら、走る時のカメラの位置へ寄せ始める

    float SmoothStep(float t)
    {
        t = std::clamp(t, 0.0f, 1.0f);
        return t * t * (3.0f - 2.0f * t);
    }
}

float StartCameraWork::ToProgress(float secondsUntilGo, float countdownSec)
{
    return std::clamp(1.0f - (secondsUntilGo - countdownSec) / LENGTH_SEC, 0.0f, 1.0f);
}

StartCameraPose StartCameraWork::Evaluate(const Scene& scene, float progress)
{
    progress = std::clamp(progress, 0.0f, 1.0f);
    if (progress < CUT_RATIO) return EvaluateDolly(scene, progress / CUT_RATIO);
    return EvaluateOrbit(scene, (progress - CUT_RATIO) / (1.0f - CUT_RATIO));
}

StartCameraPose StartCameraWork::EvaluateDolly(const Scene& scene, float t)
{
    // 車の前は (-sin, -cos)、左は (cos, -sin)（CarPhysics::Step と同じ向きの決まり）
    const float yaw = XMConvertToRadians(scene.carYawDeg);
    const float s = std::sin(yaw);
    const float c = std::cos(yaw);

    // 車の並びに沿って動かす（先頭の車から自分の車まで、途中の車の横を同じ近さで通る）
    // まっすぐ前から始めると、斜めの並びの線から外れて車にめり込むので、始まりも並びの線の延長に置く
    float startX = scene.carPos.x - s * DOLLY_ALONE_OFFSET;
    float startZ = scene.carPos.z - c * DOLLY_ALONE_OFFSET;
    if (scene.hasLeadCar)
    {
        const float lineX = scene.leadPos.x - scene.carPos.x;
        const float lineZ = scene.leadPos.z - scene.carPos.z;
        const float extend = DOLLY_LEAD_OFFSET / (std::max)(std::hypot(lineX, lineZ), 1.0f);
        startX = scene.leadPos.x + lineX * extend;
        startZ = scene.leadPos.z + lineZ * extend;
    }

    // 最初は速く、自分の車の横でゆっくり止まる
    const float eased = 1.0f - std::pow(1.0f - t, 2.2f);
    const float x = std::lerp(startX, scene.carPos.x, eased);
    const float z = std::lerp(startZ, scene.carPos.z, eased);
    const float y = scene.carPos.y;

    StartCameraPose pose;
    pose.eye = { x + c * DOLLY_SIDE, y + DOLLY_HEIGHT, z - s * DOLLY_SIDE };
    pose.target = { x, y + DOLLY_LOOK_HEIGHT, z };
    return pose;
}

StartCameraPose StartCameraWork::EvaluateOrbit(const Scene& scene, float t)
{
    // ほぼ同じ速さで回り、最後だけゆっくり止まる
    const float turn = 1.0f - std::pow(1.0f - t, 1.4f);
    const float angle = XMConvertToRadians(scene.carYawDeg + ORBIT_START_DEG * (1.0f - turn));

    // 終わりに近づいたら、走る時のカメラの位置へ寄せる（3,2,1 に切り替わる瞬間に画面が飛ばない）
    const float settle = SmoothStep((t - ORBIT_SETTLE_RATIO) / (1.0f - ORBIT_SETTLE_RATIO));
    const float distance = std::lerp(ORBIT_DISTANCE, scene.chaseDistance, settle);
    const float height = std::lerp(ORBIT_HEIGHT, scene.chaseHeight, settle);
    const float lookHeight = std::lerp(ORBIT_LOOK_HEIGHT, scene.chaseHeight * scene.chaseLookRatio, settle);

    const XMFLOAT3& car = scene.carPos;
    StartCameraPose pose;
    pose.eye = { car.x + std::sin(angle) * distance, car.y + height, car.z + std::cos(angle) * distance };
    pose.target = { car.x, car.y + lookHeight, car.z };
    return pose;
}
