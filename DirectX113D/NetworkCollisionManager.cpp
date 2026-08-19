#include "NetworkCollisionManager.h"
#include "CollisionDetector.h"
#include "CarController.h"
#include <cmath>

void NetworkCollisionManager::ResolveCollisions(CarController* localCar, const TransformData& localOffset, MultiplayerManager& networkManager)
{
    if (!localCar || !networkManager.IsOnlineMode()) return;

    // 自車がゴール済みなら他車との当たり判定を行わず、すり抜けるようにする
    if (localCar->GetRaceData().IsFinished()) return;

    float length = CarController::CAR_HALF_LENGTH;
    float width = CarController::CAR_HALF_WIDTH;

    // 自車のOBBを作成
    OBB2D myCarOBB = CollisionDetector::CreateOBB2D(
        localOffset.posX, localOffset.posZ, localOffset.rotY, width * 2.0f, length * 2.0f);

    const auto& networkCars = networkManager.GetNetworkCars();

    for (const auto& [id, carPtr] : networkCars)
    {
        NetworkCar* car = carPtr.get();

        if (car->IsFinished()) continue;

        // 相手のOBBを作成
        OBB2D otherCarOBB = CollisionDetector::CreateOBB2D(
            car->GetPosX(), car->GetPosZ(), car->GetRotY(), (width + 10.0f) * 2.0f, (length + 10.0f) * 2.0f);

        // 衝突していなければ次の車へ
        if (!CollisionDetector::CheckOBBCollision(myCarOBB, otherCarOBB)) continue;

        // 衝突時の物理的な反発計算
        float dx = myCarOBB.center.x - otherCarOBB.center.x;
        float dz = myCarOBB.center.y - otherCarOBB.center.y;
        float dist = std::sqrt(dx * dx + dz * dz);

        // 重心が完全に一致した場合のゼロ除算（NaN発生）を防止
        if (dist <= 0.001f) continue;

        // 衝突の法線ベクトルを正規化
        float normalX = dx / dist;
        float normalZ = dz / dist;

        // お互いの相対速度から、衝突の衝撃力を求める
        float relVelX = localCar->GetVelocityX() - car->GetVelX();
        float relVelZ = localCar->GetVelocityZ() - car->GetVelZ();
        float impactSpeed = -(relVelX * normalX + relVelZ * normalZ);

        // 自車が無敵時間中でなく、かつお互いが近づく方向に衝撃がある場合にノックバックを発生
        if (!localCar->IsInvincible() && impactSpeed > 0.0f)
        {
            // 反発係数（1.2f）を掛けてノックバック量を決定
            float impulse = impactSpeed * 1.2f;
            float knockbackX = normalX * impulse;
            float knockbackZ = normalZ * impulse;

            // 作用・反作用の法則に基づき、自車と相手の車に逆方向のノックバックを適用
            localCar->AddKnockback(knockbackX, knockbackZ);
            car->AddKnockback(-knockbackX, -knockbackZ);

            // 攻撃を与えたことを通信マネージャー経由で相手に通知
            networkManager.SendHitEvent(car->GetClientId(), -knockbackX, -knockbackZ);

            // 多段ヒットを防ぐため自車にクールダウンを設定
            localCar->SetInvincibleTimer(15);
        }

        // めり込みの強制解消 
        // 通信ラグで車同士が深く食い込んでしまうのを防ぐため、速度とは別に座標自体をズラして引き離す
        float separationSpeed = 6.0f;
        localCar->ShiftPosition(normalX * separationSpeed, normalZ * separationSpeed);
        car->ShiftPosition(-normalX * separationSpeed, -normalZ * separationSpeed);
    }
}