#include "NetworkCollisionManager.h"
#include "CollisionDetector.h"
#include "CarController.h"

#include <cmath>

namespace
{
    constexpr float RESTITUTION_COEF = 1.2f;   ///< 反発の強さ
    constexpr float INVINCIBLE_SEC = 0.25f;    ///< 多段ヒットを防ぐ無敵時間
    constexpr float SEPARATION_SPEED = 6.0f;   ///< めり込みを押し戻す速さ（1/60秒あたり）
    constexpr float REMOTE_BOX_MARGIN = 10.0f; ///< 他車の判定を少し大きくする量（予測の誤差を吸収する）
}

void NetworkCollisionManager::ResolveCollisions(CarController& localCar, const TransformData& localOffset,
    const RemoteCarMap& remoteCars, float stepSec)
{
    // ゴールした車はすり抜ける
    if (localCar.GetRaceData().IsFinished()) return;

    const float frames = stepSec * 60.0f;
    const float halfLength = CarController::CAR_HALF_LENGTH;
    const float halfWidth = CarController::CAR_HALF_WIDTH;

    // CreateOBB2D は「半分の幅・半分の長さ」を受け取る（2倍して渡すと車2台分の箱になる）
    const OBB2D myBox = CollisionDetector::CreateOBB2D(
        localOffset.posX, localOffset.posZ, localOffset.rotY, halfWidth, halfLength);

    for (const auto& [id, car] : remoteCars)
    {
        // ゴール済みの車と、通信が途絶えて見えていない車とはぶつからない
        if (car->IsFinished() || car->IsTimeout()) continue;

        const OBB2D otherBox = CollisionDetector::CreateOBB2D(
            car->GetPosX(), car->GetPosZ(), car->GetRotY(),
            halfWidth + REMOTE_BOX_MARGIN, halfLength + REMOTE_BOX_MARGIN);

        if (!CollisionDetector::CheckOBBCollision(myBox, otherBox)) continue;

        const float dx = myBox.center.x - otherBox.center.x;
        const float dz = myBox.center.y - otherBox.center.y;
        const float dist = std::sqrt(dx * dx + dz * dz);

        // 中心が重なった時のゼロ除算を防ぐ
        if (dist <= 0.001f) continue;

        // 相手から自車へ向かう向き
        const float normalX = dx / dist;
        const float normalZ = dz / dist;

        // めり込みは自車だけを押し出して解消する（相手は相手の画面で同じことをする）
        localCar.ShiftPosition(normalX * SEPARATION_SPEED * frames, normalZ * SEPARATION_SPEED * frames);

        // 近づく向きの速さが衝突の強さ
        const float relVelX = localCar.GetVelocityX() - car->GetVelX();
        const float relVelZ = localCar.GetVelocityZ() - car->GetVelZ();
        const float impactSpeed = -(relVelX * normalX + relVelZ * normalZ);

        // 離れていく接触と、無敵時間中は弾かない
        if (impactSpeed <= 0.0f || localCar.IsInvincible()) continue;

        // 自車だけを弾き、相手への通知は送らない
        // 通知を待つ方式は、回線の遅れの分だけ弾かれるのが遅れ、ロスすると弾かれない
        const float impulse = impactSpeed * RESTITUTION_COEF;
        localCar.AddKnockback(normalX * impulse, normalZ * impulse);
        localCar.SetInvincibleTimer(INVINCIBLE_SEC);
    }
}