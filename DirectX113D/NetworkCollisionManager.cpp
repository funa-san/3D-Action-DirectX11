#include "NetworkCollisionManager.h"
#include "CollisionDetector.h"
#include "CarController.h"
#include <cmath>

namespace {
    constexpr float RESTITUTION_COEF = 1.2f;    // 衝突時の反発係数
    constexpr int   INVINCIBLE_FRAMES = 15;     // 多段ヒット防止の無敵時間（フレーム数）
    constexpr float SEPARATION_SPEED = 6.0f;    // めり込み強制解消の速度
}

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

        // 有効な衝突時のみ処理
        if (!localCar->IsInvincible() && impactSpeed > 0.0f)
        {
            float impulse = impactSpeed * RESTITUTION_COEF;
            float knockbackX = normalX * impulse;
            float knockbackZ = normalZ * impulse;

            // お互いを逆方向へ弾き飛ばす
            localCar->AddKnockback(knockbackX, knockbackZ);
            car->AddKnockback(-knockbackX, -knockbackZ);

            // 同時送信による二重ノックバックを防ぐため、速度が大きい側からのみ通知
            float mySpeedSq = localCar->GetVelocityX() * localCar->GetVelocityX() + localCar->GetVelocityZ() * localCar->GetVelocityZ();
            float otherSpeedSq = car->GetVelX() * car->GetVelX() + car->GetVelZ() * car->GetVelZ();

            if (mySpeedSq >= otherSpeedSq)
            {
                networkManager.SendHitEvent(car->GetClientId(), -knockbackX, -knockbackZ);
            }

            localCar->SetInvincibleTimer(INVINCIBLE_FRAMES); // 多段ヒット防止
        }

        // めり込みの解消 
        localCar->ShiftPosition(normalX * SEPARATION_SPEED, normalZ * SEPARATION_SPEED);
        car->ShiftPosition(-normalX * SEPARATION_SPEED, -normalZ * SEPARATION_SPEED);
    }
}