#include "NetworkCar.h"
#include "GameObject.h"
#include "ModelFactory.h"
#include "MathUtility.h"

#include <algorithm>
#include <cmath>

NetworkCar::NetworkCar() = default;
NetworkCar::~NetworkCar() = default;

void NetworkCar::Init(ID3D11Device* device, uint8_t clientId, float allScale,
    const TransformData& carTransform,
    const TransformData& wheelFL, const TransformData& wheelFR,
    const TransformData& wheelRL, const TransformData& wheelRR)
{
    m_clientId = clientId;
    m_allScale = allScale;

    m_baseCar = carTransform;
    m_baseFL = wheelFL;
    m_baseFR = wheelFR;
    m_baseRL = wheelRL;
    m_baseRR = wheelRR;

    ModelType* bodyModel = ModelFactory::Instance().GetType(device, "Asset/Model/Carbody.mymesh");
    ModelType* wheelModel = ModelFactory::Instance().GetType(device, "Asset/Model/wheel.mymesh");

    m_bodyObj = std::make_unique<GameObject>(bodyModel);
    m_wheelFL = std::make_unique<GameObject>(wheelModel);
    m_wheelFR = std::make_unique<GameObject>(wheelModel);
    m_wheelRL = std::make_unique<GameObject>(wheelModel);
    m_wheelRR = std::make_unique<GameObject>(wheelModel);
}

void NetworkCar::UpdateFromPacket(const PacketCarUpdate& packet, uint32_t packetAgeMs, uint32_t nowLocalMs)
{
    const Motion received = RemotePrediction::FromPacket(packet);

    float yawRateDeg = 0.0f;
    float courseRateDeg = 0.0f;
    float progressRate = 0.0f;

    if (m_hasReceivedPacket)
    {
        // 送信時刻の差から、車の向き・進む向き・進行度が変わる速さを求める
        const uint32_t intervalMs = packet.sendTimeMs - m_latest.sendTimeMs;
        yawRateDeg = RemotePrediction::EstimateYawRateDeg(m_latest.motion.yawDeg, received.yawDeg, intervalMs);
        courseRateDeg = RemotePrediction::EstimateCourseRateDeg(m_latest.motion, received, intervalMs);
        if (RemotePrediction::IsRateIntervalValid(intervalMs))
        {
            const float intervalSec = static_cast<float>(intervalMs) / 1000.0f;
            progressRate = (packet.raceProgress - m_latest.raceProgress) / intervalSec;
        }

        // 今この瞬間に表示している動きを、補正の起点として残す
        m_render = ComputeRenderMotion(nowLocalMs);
    }

    m_blendStart = m_render;
    m_blendStartLocalMs = nowLocalMs;

    // 最新の状態を記録する
    m_latest.motion = received;
    m_latest.motion.yawRateDeg = yawRateDeg;
    m_latest.motion.courseRateDeg = courseRateDeg;

    m_latest.raceProgress = packet.raceProgress;
    m_latest.progressRate = progressRate;
    m_latest.sequence = packet.sequence;
    m_latest.sendTimeMs = packet.sendTimeMs;
    m_latest.receivedLocalMs = nowLocalMs;
    m_latest.ageAtReceiveMs = packetAgeMs;

    m_rotX = packet.rotX;
    m_rotZ = packet.rotZ;

    // 前輪の角度は、自車と同じ換算で操作から作る
    m_steerAngle = CarWheelAnimator::ToSteerDeg(received.input.turn);
    m_isHandbrake = received.input.handbrake;
    m_isFinished = (packet.flags.isFinished == 1);
    m_secondsSinceReceive = 0.0f;

    // 初回と、大きくずれた時は滑らせずに瞬間移動する（遠くから飛んでくるのを防ぐ）
    const Motion predicted = PredictLatest(nowLocalMs);
    const float dx = predicted.posX - m_render.posX;
    const float dz = predicted.posZ - m_render.posZ;
    if (!m_hasReceivedPacket || dx * dx + dz * dz > SNAP_DISTANCE * SNAP_DISTANCE)
    {
        m_render = predicted;
        m_blendStart = predicted;
        m_renderProgress = packet.raceProgress;
    }

    m_hasReceivedPacket = true;
}

void NetworkCar::Update(float dt, uint32_t nowLocalMs)
{
    if (!m_hasReceivedPacket) return;

    m_secondsSinceReceive = static_cast<float>(nowLocalMs - m_latest.receivedLocalMs) / 1000.0f;
    m_render = ComputeRenderMotion(nowLocalMs);

    // 順位計算に使う進行度も、位置と同じだけ先読みする
    m_renderProgress = m_latest.raceProgress
        + m_latest.progressRate * RemotePrediction::ToPredictSec(GetAgeSec(nowLocalMs));

    // 車輪は 1/60秒あたりの速度で動かす
    m_animator.Update(dt,
        m_render.velX / RemotePrediction::FRAMES_PER_SEC,
        m_render.velZ / RemotePrediction::FRAMES_PER_SEC,
        m_render.yawDeg, m_steerAngle, m_isHandbrake);

    ApplyAllParts(MakeWorldTransform(m_render));
    m_bodyObj->Update();
}

void NetworkCar::Draw(ID3D11DeviceContext* context, DirectX::XMMATRIX view, DirectX::XMMATRIX proj)
{
    // 通信が途絶えた車は描かない
    if (IsTimeout()) return;

    DrawAllParts(context, view, proj, m_isFinished ? 0.2f : 1.0f);
}

void NetworkCar::DrawGhost(ID3D11DeviceContext* context, DirectX::XMMATRIX view, DirectX::XMMATRIX proj)
{
    if (IsTimeout() || m_isFinished) return;

    // 届いたままの位置（遅延ぶん後ろに見える）で描いてから、表示位置に戻す
    ApplyAllParts(MakeWorldTransform(m_latest.motion));
    m_bodyObj->Update();
    DrawAllParts(context, view, proj, 0.3f);

    ApplyAllParts(MakeWorldTransform(m_render));
    m_bodyObj->Update();
}

float NetworkCar::GetAgeSec(uint32_t nowLocalMs) const
{
    // 送信からの時間 = 受信した時点の遅れ + 受信してからの時間
    const uint32_t sinceReceiveMs = nowLocalMs - m_latest.receivedLocalMs;
    return static_cast<float>(m_latest.ageAtReceiveMs + sinceReceiveMs) / 1000.0f;
}

NetworkCar::Motion NetworkCar::PredictLatest(uint32_t nowLocalMs) const
{
    // 計算は RemotePrediction に任せる（誤差の計測でも同じ関数を使い、表示と計測がずれないようにする）
    return RemotePrediction::Predict(m_predictionMode, m_latest.motion, GetAgeSec(nowLocalMs), m_carParams);
}

NetworkCar::Motion NetworkCar::ComputeRenderMotion(uint32_t nowLocalMs) const
{
    const Motion target = PredictLatest(nowLocalMs);

    // 補正を始めてからの経過時間と、寄せ終わりまでの進み具合（0→1）
    const float rawElapsedSec = static_cast<float>(nowLocalMs - m_blendStartLocalMs) / 1000.0f;
    const float blendElapsedSec = std::min(rawElapsedSec, BLEND_SEC);
    const float blendRatio = blendElapsedSec / BLEND_SEC;

    Motion render;

    // 速度は古い動きから新しい動きへ徐々に切り替える
    render.velX = std::lerp(m_blendStart.velX, target.velX, blendRatio);
    render.velZ = std::lerp(m_blendStart.velZ, target.velZ, blendRatio);
    render.yawRateDeg = std::lerp(m_blendStart.yawRateDeg, target.yawRateDeg, blendRatio);

    // 古い動きをそのまま延ばした位置から、予測した位置へ寄せる
    const float extendedPosX = m_blendStart.posX + render.velX * blendElapsedSec;
    const float extendedPosZ = m_blendStart.posZ + render.velZ * blendElapsedSec;
    const float extendedYawDeg = m_blendStart.yawDeg + render.yawRateDeg * blendElapsedSec;

    render.posX = std::lerp(extendedPosX, target.posX, blendRatio);
    render.posY = std::lerp(m_blendStart.posY, target.posY, blendRatio);
    render.posZ = std::lerp(extendedPosZ, target.posZ, blendRatio);
    render.yawDeg = MathUtility::WrapDegrees(
        extendedYawDeg + MathUtility::ShortestAngleDeltaDeg(extendedYawDeg, target.yawDeg) * blendRatio);
    return render;
}

TransformData NetworkCar::MakeWorldTransform(const Motion& motion) const
{
    TransformData world;
    world.posX = motion.posX;
    world.posY = motion.posY;
    world.posZ = motion.posZ;
    world.rotX = m_rotX;
    world.rotY = motion.yawDeg;
    world.rotZ = m_rotZ;
    world.scale = m_allScale;
    return world;
}

void NetworkCar::ApplyAllParts(const TransformData& world)
{
    using Wheel = CarWheelAnimator::Wheel;

    CarWheelAnimator::ApplyPartTransform(m_bodyObj.get(), m_baseCar, world, 0.0f, 0.0f);

    CarWheelAnimator::ApplyPartTransform(m_wheelFL.get(), m_baseFL, world,
        m_animator.GetSpinAngle(Wheel::FrontLeft), m_animator.GetSteerAngle(Wheel::FrontLeft));
    CarWheelAnimator::ApplyPartTransform(m_wheelFR.get(), m_baseFR, world,
        m_animator.GetSpinAngle(Wheel::FrontRight), m_animator.GetSteerAngle(Wheel::FrontRight));
    CarWheelAnimator::ApplyPartTransform(m_wheelRL.get(), m_baseRL, world,
        m_animator.GetSpinAngle(Wheel::RearLeft), 0.0f);
    CarWheelAnimator::ApplyPartTransform(m_wheelRR.get(), m_baseRR, world,
        m_animator.GetSpinAngle(Wheel::RearRight), 0.0f);
}

void NetworkCar::DrawAllParts(ID3D11DeviceContext* context,
    DirectX::XMMATRIX view, DirectX::XMMATRIX proj, float alpha)
{
    GameObject* parts[] = {
        m_bodyObj.get(), m_wheelFL.get(), m_wheelFR.get(), m_wheelRL.get(), m_wheelRR.get()
    };

    for (GameObject* part : parts)
    {
        if (!part) continue;
        part->SetAlpha(alpha);
        part->Draw(context, view, proj);
    }
}