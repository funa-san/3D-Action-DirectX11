#include "Game/Car/CarEffects.h"
#include "Game/Car/CarController.h"
#include "Game/Race/IRaceCourse.h"
#include "Domain/Car/CarPhysics.h"
#include "Engine/Graphics/Effect/ParticleSystem.h"
#include "Engine/Graphics/Effect/TireMarkRenderer.h"

#include <algorithm>
#include <cmath>

void CarEffects::Clear()
{
    m_smokeEmitAccumulator = 0.0f;
    m_smokeEmitLeft = true;
    m_localTireMarks = TireMarkEmitter{};
    m_remoteTireMarks.clear();
    m_newTireMarks.clear();
}

void CarEffects::Update(float dt, const CarController* localCar, std::span<const OtherCarEffectSource> otherCars,
    const CarPartsTransforms& parts, IRaceCourse& course)
{
    // 描いてある痕が薄れていく時間は、車がいなくても進める
    TireMarkRenderer::Instance().Update(dt);
    if (!localCar) return;

    EmitTireSmoke(dt, *localCar, parts);
    AddTireMarks(*localCar, otherCars, parts, course);
}

// --------------------------------------------------------
// タイヤスモーク
// --------------------------------------------------------
void CarEffects::EmitTireSmoke(float dt, const CarController& localCar, const CarPartsTransforms& parts)
{
    if (!localCar.IsDrifting()) return;

    // 滑りの強さを 0.0〜1.0 に正規化する（閾値ちょうどでは薄く、大きく滑るほど濃く）
    const float lateral = std::abs(localCar.GetLateralSpeed());
    const float intensity = std::clamp((lateral - CarPhysics::SLIDE_THRESHOLD) / SMOKE_FULL_SLIDE, SMOKE_MIN_INTENSITY, 1.0f);

    const DirectX::XMFLOAT3 velocity = {
        localCar.GetVelocityX() * 60.0f, // 1/60秒あたりの速度を秒速へ変換
        0.0f,
        localCar.GetVelocityZ() * 60.0f
    };

    ParticleSystem& particles = ParticleSystem::Instance();
    const ParticleSystem::SmokeSettings& smoke = particles.GetSmokeSettings();

    // 1秒あたりの発生数を滑りの強さで変える（最大の量はデバッグUIで調整できる）
    m_smokeEmitAccumulator += smoke.emitPerSec * intensity * dt;
    if (m_smokeEmitAccumulator < 1.0f) return;

    // 出す位置をずらす向きは、モデルの軸の向きに左右されないよう、物理の向きとワールドのタイヤ位置から作る
    // 前: 物理と同じ向き（向き 0 度で +Z） / 外側: 後輪2つの中点から各タイヤへ向かう水平の向き
    const TransformData carPose = localCar.GetRenderPose();
    const DirectX::XMFLOAT3 rearLeft = GetPartWorldPos(parts.wheelRL, carPose);
    const DirectX::XMFLOAT3 rearRight = GetPartWorldPos(parts.wheelRR, carPose);

    float sinYaw = 0.0f, cosYaw = 1.0f;
    DirectX::XMScalarSinCos(&sinYaw, &cosYaw, DirectX::XMConvertToRadians(carPose.rotY));
    const DirectX::XMVECTOR forward = DirectX::XMVectorSet(sinYaw, 0.0f, cosYaw, 0.0f);
    const DirectX::XMVECTOR leftward = DirectX::XMVector3Normalize(DirectX::XMVectorSet(
        rearLeft.x - rearRight.x, 0.0f, rearLeft.z - rearRight.z, 0.0f));

    // 3方向のずらしをまとめた量（外側だけは左右で向きが変わるので、ループの中で足す）
    const DirectX::XMVECTOR commonOffset = DirectX::XMVectorAdd(
        DirectX::XMVectorScale(forward, smoke.offsetForward),
        DirectX::XMVectorSet(0.0f, smoke.offsetUp, 0.0f, 0.0f));

    while (m_smokeEmitAccumulator >= 1.0f)
    {
        m_smokeEmitAccumulator -= 1.0f;

        // 後輪2つから交互に出す
        const bool isLeft = m_smokeEmitLeft;
        m_smokeEmitLeft = !m_smokeEmitLeft;

        const DirectX::XMFLOAT3& wheelPos = isLeft ? rearLeft : rearRight;
        const DirectX::XMVECTOR outward = isLeft ? leftward : DirectX::XMVectorNegate(leftward);

        DirectX::XMFLOAT3 emitPos;
        DirectX::XMStoreFloat3(&emitPos, DirectX::XMVectorAdd(
            DirectX::XMVectorAdd(DirectX::XMLoadFloat3(&wheelPos), commonOffset),
            DirectX::XMVectorScale(outward, smoke.offsetOutward)));

        particles.EmitTireSmoke(emitPos, velocity, intensity);
    }
}

// --------------------------------------------------------
// タイヤ痕
// --------------------------------------------------------
void CarEffects::AddTireMarks(const CarController& localCar, std::span<const OtherCarEffectSource> otherCars,
    const CarPartsTransforms& parts, IRaceCourse& course)
{
    TireMarkRenderer& renderer = TireMarkRenderer::Instance();
    const float width = renderer.GetSettings().width;
    m_newTireMarks.clear();

    // 道の上にいる車だけ付ける（道かどうかはコースの点を順に調べるので、ドリフト中の車だけにする）
    const auto canMark = [&course](const CarMotionState& motion)
        {
            return TireMarkEmitter::GetDriftStrength(motion) > 0.0f
                && course.CheckOnRoad({ motion.pose.posX, motion.pose.posY, motion.pose.posZ });
        };

    const CarMotionState local = localCar.GetMotionState();
    m_localTireMarks.Update(local, parts, canMark(local), width, m_newTireMarks);

    // いなくなった他車の帯を忘れる（同じ ID の人が次に来ても、前の人の帯からつながない）
    std::erase_if(m_remoteTireMarks, [otherCars](const auto& entry)
        {
            return std::none_of(otherCars.begin(), otherCars.end(),
                [id = entry.first](const OtherCarEffectSource& car) { return car.clientId == id; });
        });

    // 他車も、描いている姿勢と速さから同じ計算で付ける（痕のための通信は要らない）
    for (const OtherCarEffectSource& car : otherCars)
    {
        m_remoteTireMarks[car.clientId].Update(car.motion, parts, car.isVisible && canMark(car.motion), width, m_newTireMarks);
    }

    for (const TireMarkSegment& segment : m_newTireMarks)
    {
        renderer.Add(segment);
    }
}

DirectX::XMFLOAT3 CarEffects::GetPartWorldPos(const TransformData& localTransform, const TransformData& carPose)
{
    // 見た目の部品（CarModelComponent）と同じ合成順・同じ表示用の姿勢にして、見えているタイヤ位置と一致させる
    const DirectX::XMMATRIX mLocal =
        DirectX::XMMatrixTranslation(localTransform.posX, localTransform.posY, localTransform.posZ);

    const DirectX::XMMATRIX mAll =
        DirectX::XMMatrixScaling(carPose.scale, carPose.scale, carPose.scale) *
        DirectX::XMMatrixRotationRollPitchYaw(
            DirectX::XMConvertToRadians(carPose.rotX),
            DirectX::XMConvertToRadians(carPose.rotY),
            DirectX::XMConvertToRadians(carPose.rotZ)) *
        DirectX::XMMatrixTranslation(carPose.posX, carPose.posY, carPose.posZ);

    DirectX::XMFLOAT3 result;
    DirectX::XMStoreFloat3(&result, (mLocal * mAll).r[3]);
    return result;
}
