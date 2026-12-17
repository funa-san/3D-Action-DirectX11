#include "Game/RemoteCar/RemoteCarCollision.h"
#include "Engine/Utility/CollisionDetector.h"
#include "Game/Car/CarController.h"
#include "Engine/Utility/JsonRead.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <iostream>

namespace
{
    constexpr float INVINCIBLE_SEC = 0.25f;    ///< 多段ヒットを防ぐ無敵時間
    constexpr float SEPARATION_SPEED = 6.0f;   ///< めり込みを押し戻す速さ（1/60秒あたり）
    constexpr float MAX_KNOCK = 60.0f;         ///< 弾きの上限（1/60秒あたり）。ダッシュ同士の正面衝突でも、サーバーの速さの検証（最高速の3倍）を超えないように
}

RemoteCarCollision::Tuning& RemoteCarCollision::GetTuning()
{
    static Tuning s_tuning;
    return s_tuning;
}

bool RemoteCarCollision::LoadTuning(const char* path)
{
    nlohmann::json j;
    if (!JsonRead::LoadFile(path, j) || !j.is_object()) return false;

    Tuning& tuning = GetTuning();
    JsonRead::Float(JsonRead::Child(j, "restitution"), tuning.restitution);
    JsonRead::Float(JsonRead::Child(j, "base_knock"), tuning.baseKnock);
    JsonRead::Float(JsonRead::Child(j, "half_length"), tuning.halfLength);
    JsonRead::Float(JsonRead::Child(j, "half_width"), tuning.halfWidth);
    JsonRead::Float(JsonRead::Child(j, "remote_margin"), tuning.remoteMargin);
    return true;
}

bool RemoteCarCollision::SaveTuning(const char* path)
{
    const Tuning& tuning = GetTuning();
    const nlohmann::json j = {
        { "restitution", tuning.restitution },
        { "base_knock", tuning.baseKnock },
        { "half_length", tuning.halfLength },
        { "half_width", tuning.halfWidth },
        { "remote_margin", tuning.remoteMargin },
    };

    std::ofstream file(path);
    if (!file.is_open())
    {
        std::cout << "[Config Error] Failed to write " << path << std::endl;
        return false;
    }
    file << std::setw(4) << j << std::endl;
    return true;
}

namespace
{
    /// @brief 最後のステップで判定に使った箱（開発用の表示が読む）
    RemoteCarCollision::DebugBoxes& DebugBoxesStorage()
    {
        static RemoteCarCollision::DebugBoxes s_boxes;
        return s_boxes;
    }
}

const RemoteCarCollision::DebugBoxes& RemoteCarCollision::GetDebugBoxes()
{
    return DebugBoxesStorage();
}

void RemoteCarCollision::Resolve(CarController& localCar, const TransformData& localPose,
    const RemoteCarManager::CarMap& remoteCars, const FixedStepInfo& step)
{
    DebugBoxes& debug = DebugBoxesStorage();
    debug.hasMyBox = false;
    debug.others.clear();

    // ゴールした車はすり抜ける
    if (localCar.GetRaceData().IsFinished()) return;

    const Tuning& tuning = GetTuning();
    const float frames = step.sec * RemotePrediction::FRAMES_PER_SEC;
    const float halfLength = tuning.halfLength;
    const float halfWidth = tuning.halfWidth;

    // CreateOBB2D は「半分の幅・半分の長さ」を受け取る（2倍して渡すと車2台分の箱になる）
    const OBB2D myBox = CollisionDetector::CreateOBB2D(
        localPose.posX, localPose.posZ, localPose.rotY, halfWidth, halfLength);
    debug.hasMyBox = true;
    debug.myBox = myBox;
    debug.myY = localPose.posY;

    for (const auto& [id, remote] : remoteCars)
    {
        const RemoteCarDrive& car = *remote.drive;

        // ゴール済みの車と、通信が途絶えて見えていない車とはぶつからない
        if (car.IsFinished() || car.IsTimeout()) continue;

        // 自車と同じ時刻の他車で判定する（表示と同じ計算なので、見えている動きともずれない）
        const RemoteMotion other = car.GetMotionAt(step.timeMs);

        const OBB2D otherBox = CollisionDetector::CreateOBB2D(
            other.posX, other.posZ, other.yawDeg,
            halfWidth + tuning.remoteMargin, halfLength + tuning.remoteMargin);

        const bool isHit = CollisionDetector::CheckOBBCollision(myBox, otherBox);
        debug.others.push_back(DebugBoxes::Other{ id, otherBox, other.posY, isHit });
        if (!isHit) continue;

        debug.lastHitMs = step.timeMs;
        debug.hasHit = true;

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

        // 近づく向きの速さが衝突の強さ（他車の速度は秒速なので、自車と同じ 1/60秒あたりに直す）
        const float relVelX = localCar.GetVelocityX() - other.velX / RemotePrediction::FRAMES_PER_SEC;
        const float relVelZ = localCar.GetVelocityZ() - other.velZ / RemotePrediction::FRAMES_PER_SEC;
        const float impactSpeed = -(relVelX * normalX + relVelZ * normalZ);

        // 離れていく接触と、無敵時間中は弾かない
        if (impactSpeed <= 0.0f || localCar.IsInvincible()) continue;

        // 自車だけを弾き、相手への通知は送らない
        // 通知を待つ方式は、回線の遅れの分だけ弾かれるのが遅れ、ロスすると弾かれない
        // 近づく速さに比例する分だけだと、並んで軽く触れた時は弾きが小さく、横のグリップですぐ消えてしまう
        // 決まった量を足して、横に滑り出す（SLIDE_THRESHOLD を超える）くらいまで弾く
        const float impulse = (std::min)(impactSpeed * tuning.restitution + tuning.baseKnock, MAX_KNOCK);
        localCar.AddKnockback(normalX * impulse, normalZ * impulse);
        localCar.SetInvincibleTimer(INVINCIBLE_SEC);
    }
}