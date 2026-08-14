#include "NetworkCollisionManager.h"
#include "CollisionDetector.h"
#include "CarController.h"
#include <cmath>

void NetworkCollisionManager::ResolveCollisions(CarController* localCar, const TransformData& localOffset, MultiplayerManager& networkManager)
{
    if (!localCar || !networkManager.IsOnlineMode()) return;

    float length = CarController::CAR_HALF_LENGTH;
    float width = CarController::CAR_HALF_WIDTH;

    // 自車のOBB（当たり判定ボックス）を作成
    OBB2D myCarOBB = CollisionDetector::CreateOBB2D(
        localOffset.posX, localOffset.posZ, localOffset.rotY, width * 2.0f, length * 2.0f);

    const auto& networkCars = networkManager.GetNetworkCars();

    for (const auto& [id, carPtr] : networkCars)
    {
        NetworkCar* car = carPtr.get();

        // 相手のOBB（
        OBB2D otherCarOBB = CollisionDetector::CreateOBB2D(
            car->GetPosX(), car->GetPosZ(), car->GetRotY(), (width + 10.0f) * 2.0f, (length + 10.0f) * 2.0f);

        // 衝突していなければ次の車へ
        if (!CollisionDetector::CheckOBBCollision(myCarOBB, otherCarOBB)) continue;

        // 衝突時の物理計算
        float dx = myCarOBB.center.x - otherCarOBB.center.x;
        float dz = myCarOBB.center.y - otherCarOBB.center.y;
        float dist = std::sqrt(dx * dx + dz * dz);

        if (dist <= 0.001f) continue; // ゼロ割り防止

        float normalX = dx / dist;
        float normalZ = dz / dist;

        float relVelX = localCar->GetVelocityX() - car->GetVelX();
        float relVelZ = localCar->GetVelocityZ() - car->GetVelZ();
        float impactSpeed = -(relVelX * normalX + relVelZ * normalZ);

        // 自車が無敵時間中でなく、かつ衝撃がある場合にノックバックを発生させる
        if (!localCar->IsInvincible() && impactSpeed > 0.0f)
        {
            float impulse = impactSpeed * 1.2f;
            float knockbackX = normalX * impulse;
            float knockbackZ = normalZ * impulse;

            // 自車と相手の車にノックバックを適用
            localCar->AddKnockback(knockbackX, knockbackZ);
            car->AddKnockback(-knockbackX, -knockbackZ);

            // 通信マネージャーに報告
            networkManager.SendHitEvent(car->GetClientId(), -knockbackX, -knockbackZ);

            // 自車にクールダウンを設定
            localCar->SetInvincibleTimer(15);
        }

        // めり込みの強制解消
        float separationSpeed = 6.0f;
        localCar->ShiftPosition(normalX * separationSpeed, normalZ * separationSpeed);
        car->ShiftPosition(-normalX * separationSpeed, -normalZ * separationSpeed);
    }
}