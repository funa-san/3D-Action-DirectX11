#include "Game/Car/TireMarkEmitter.h"
#include "Domain/Car/CarPhysics.h"

#include <algorithm>
#include <cmath>

using namespace DirectX;

float TireMarkEmitter::GetDriftStrength(const CarMotionState& motion)
{
    // 速度のうち、車体の真横を向いた分（車の右は (-cos, sin)。CarPhysics::Step と同じ）
    const float yaw = XMConvertToRadians(motion.pose.rotY);
    const float lateral = std::abs(-motion.velocityX * std::cos(yaw) + motion.velocityZ * std::sin(yaw));
    if (lateral <= CarPhysics::SLIDE_THRESHOLD) return 0.0f;

    return std::clamp((lateral - CarPhysics::SLIDE_THRESHOLD) / FULL_SLIDE_SPEED, MIN_STRENGTH, 1.0f);
}

void TireMarkEmitter::Update(const CarMotionState& motion, const CarPartsTransforms& parts, bool canMark,
    float width, std::vector<TireMarkSegment>& out)
{
    const float strength = canMark ? GetDriftStrength(motion) : 0.0f;

    const TransformData& pose = motion.pose;
    const XMMATRIX world =
        XMMatrixScaling(pose.scale, pose.scale, pose.scale) *
        XMMatrixRotationRollPitchYaw(XMConvertToRadians(pose.rotX), XMConvertToRadians(pose.rotY), XMConvertToRadians(pose.rotZ)) *
        XMMatrixTranslation(pose.posX, pose.posY, pose.posZ);

    const std::array<const TransformData*, 2> wheels = { &parts.wheelRL, &parts.wheelRR };
    for (size_t i = 0; i < wheels.size(); ++i)
    {
        const XMVECTOR local = XMVectorSet(wheels[i]->posX, wheels[i]->posY, wheels[i]->posZ, 1.0f);
        XMFLOAT3 wheelPos;
        XMStoreFloat3(&wheelPos, XMVector3TransformCoord(local, world));

        // タイヤの中心ではなく、地面の高さに付ける
        wheelPos.y = pose.posY + HEIGHT_OFFSET;
        UpdateTrail(m_trails[i], wheelPos, strength, width, out);
    }
}

void TireMarkEmitter::UpdateTrail(Trail& trail, const XMFLOAT3& wheelPos, float strength,
    float width, std::vector<TireMarkSegment>& out)
{
    if (!trail.isActive)
    {
        // 滑り始めた所を起点にする（濃さ 0 から始めて、始まりをぼかす）
        if (strength > 0.0f)
        {
            trail = Trail{};
            trail.isActive = true;
            trail.center = wheelPos;
        }
        return;
    }

    const float dx = wheelPos.x - trail.center.x;
    const float dz = wheelPos.z - trail.center.z;
    const float length = std::hypot(dx, dz);

    // 区切りの長さになるまで動くのを待つ
    if (length < MIN_LENGTH) return;

    // 他車が大きく補正されて飛んだ時は、つながない（コースを横切る線が出てしまう）
    if (length > MAX_LENGTH)
    {
        trail.isActive = false;
        return;
    }

    // 幅は、進んだ向きに対して真横に付ける（車体の向きではなく、地面をこすった向き）
    const float sideX = -dz / length * width * 0.5f;
    const float sideZ = dx / length * width * 0.5f;

    if (!trail.hasEdge)
    {
        trail.left = { trail.center.x + sideX, trail.center.y, trail.center.z + sideZ };
        trail.right = { trail.center.x - sideX, trail.center.y, trail.center.z - sideZ };
        trail.hasEdge = true;
    }

    TireMarkSegment segment;
    segment.fromLeft = trail.left;
    segment.fromRight = trail.right;
    segment.toLeft = { wheelPos.x + sideX, wheelPos.y, wheelPos.z + sideZ };
    segment.toRight = { wheelPos.x - sideX, wheelPos.y, wheelPos.z - sideZ };
    segment.fromStrength = trail.strength;
    segment.toStrength = strength;
    out.push_back(segment);

    trail.center = wheelPos;
    trail.left = segment.toLeft;
    trail.right = segment.toRight;
    trail.strength = strength;

    // 滑り終わった：濃さ 0 まで薄くした区切りを最後に付けて終える
    if (strength <= 0.0f) trail.isActive = false;
}
