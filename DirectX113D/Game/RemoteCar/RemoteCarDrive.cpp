#include "Game/RemoteCar/RemoteCarDrive.h"
#include "Game/Car/CarWheelAnimator.h"
#include "Engine/Utility/MathUtility.h"

#include <algorithm>
#include <cmath>

namespace
{
    /**
     * @brief 2つの時刻の差を、符号付きのミリ秒で求める
     * @details 32bit の時刻は一周するので、引き算してから符号付きにする（a が b より前なら負になる）
     * @return a - b
     */
    int32_t DiffMs(uint32_t a, uint32_t b)
    {
        return static_cast<int32_t>(a - b);
    }
}

RemoteCarDrive::RemoteCarDrive(uint8_t clientId, float allScale,
    const CarPhysicsParams& carParams, RemotePrediction::Mode predictionMode)
    : m_clientId(clientId)
    , m_allScale(allScale)
    , m_predictionMode(predictionMode)
    , m_carParams(carParams)
{
}

void RemoteCarDrive::ApplyState(const RemoteCarState& state, uint32_t nowLocalMs)
{
    const Motion& received = state.motion;

    // 受け取った瞬間に見せていた動き（補正の起点にする）。最新の状態を書き換える前に求める
    const Motion current = m_hasReceivedPacket ? ComputeRenderMotion(nowLocalMs) : Motion{};

    float yawRateDeg = 0.0f;
    float courseRateDeg = 0.0f;
    float progressRate = 0.0f;

    if (m_hasReceivedPacket)
    {
        // 状態の時刻の差から、車の向き・進む向き・進行度が変わる速さを求める
        const uint32_t intervalMs = state.stateServerMs - m_latest.sendTimeMs;
        yawRateDeg = RemotePrediction::EstimateYawRateDeg(m_latest.motion.yawDeg, received.yawDeg, intervalMs);
        courseRateDeg = RemotePrediction::EstimateCourseRateDeg(m_latest.motion, received, intervalMs);
        if (RemotePrediction::IsRateIntervalValid(intervalMs))
        {
            const float intervalSec = static_cast<float>(intervalMs) / 1000.0f;
            progressRate = (state.raceProgress - m_latest.raceProgress) / intervalSec;
        }
    }

    // 最新の状態を記録する
    m_latest.motion = received;
    m_latest.motion.yawRateDeg = yawRateDeg;
    m_latest.motion.courseRateDeg = courseRateDeg;

    m_latest.raceProgress = state.raceProgress;
    m_latest.progressRate = progressRate;
    m_latest.sendTimeMs = state.stateServerMs;
    m_latest.receivedLocalMs = nowLocalMs;
    m_latest.ageAtReceiveMs = state.ageMs;

    m_rotX = state.rotX;
    m_rotZ = state.rotZ;

    // 前輪の角度は、自車と同じ換算で操作から作る
    m_steerAngle = CarWheelAnimator::ToSteerDeg(received.input.turn);
    m_isHandbrake = received.input.handbrake;
    // ゴールした知らせが初めて届いたら、送り手がゴールした時刻を、このPCの時計で覚える
    // （届いた時刻ではなく、遅れの分だけ戻した「その状態が作られた時刻」。回線の遅い人が後ろに並ばないように）
    if (state.isFinished && !m_isFinished)
    {
        m_finishTimeMs = nowLocalMs - state.ageMs;
    }
    m_isFinished = state.isFinished;
    m_secondsSinceReceive = 0.0f;

    // 受け取った時刻から、見せていた動きを新しい状態へ寄せ始める
    m_blendStart = current;
    m_blendStartLocalMs = nowLocalMs;

    // 初回と、大きくずれた時は滑らせずに瞬間移動する（遠くから飛んでくるのを防ぐ）
    const Motion predicted = PredictLatest(nowLocalMs);
    const float dx = predicted.posX - current.posX;
    const float dz = predicted.posZ - current.posZ;
    if (!m_hasReceivedPacket || dx * dx + dz * dz > SNAP_DISTANCE * SNAP_DISTANCE)
    {
        m_blendStart = predicted;
        m_render = predicted;
        m_renderProgress = state.raceProgress;
    }

    m_hasReceivedPacket = true;
}

void RemoteCarDrive::UpdateDisplay(uint32_t displayLocalMs)
{
    if (!m_hasReceivedPacket) return;

    // 描く時刻は受け取った時刻より少し前のこともあるので、負は 0 にする
    m_secondsSinceReceive = std::max(0.0f,
        static_cast<float>(DiffMs(displayLocalMs, m_latest.receivedLocalMs)) / 1000.0f);

    m_render = ComputeRenderMotion(displayLocalMs);

    // 順位計算に使う進行度も、位置と同じ時刻まで先読みする
    m_renderProgress = m_latest.raceProgress
        + m_latest.progressRate * RemotePrediction::ToPredictSec(GetAgeSec(displayLocalMs));
}

CarMotionState RemoteCarDrive::GetMotionState() const
{
    CarMotionState state;
    state.pose = MakeWorldTransform(m_render);

    // タイヤの回転は 1/60秒あたりの速度で動かす（自車と同じ単位）
    state.velocityX = m_render.velX / RemotePrediction::FRAMES_PER_SEC;
    state.velocityZ = m_render.velZ / RemotePrediction::FRAMES_PER_SEC;
    state.steerDeg = m_steerAngle;
    state.isHandbrake = m_isHandbrake;
    return state;
}

float RemoteCarDrive::GetAgeSec(uint32_t localMs) const
{
    // 送信からの時間 = 受信した時点の遅れ + 受信してからの時間
    // 受信より前の時刻を聞かれると「受信してから」が負になり、届いた状態から少し巻き戻した位置になる
    // （物理のステップや表示の時刻は、そのフレームで受け取った時刻より前のことがある）
    const int32_t sinceReceiveMs = DiffMs(localMs, m_latest.receivedLocalMs);
    return static_cast<float>(static_cast<int32_t>(m_latest.ageAtReceiveMs) + sinceReceiveMs) / 1000.0f;
}

RemoteCarDrive::Motion RemoteCarDrive::PredictLatest(uint32_t localMs) const
{
    // 計算は RemotePrediction に任せる（誤差の計測でも同じ関数を使い、表示と計測がずれないようにする）
    return RemotePrediction::Predict(m_predictionMode, m_latest.motion, GetAgeSec(localMs), m_carParams);
}

RemoteCarDrive::Motion RemoteCarDrive::ComputeRenderMotion(uint32_t localMs) const
{
    const Motion target = PredictLatest(localMs);

    // 先読みしない時は、滑らかに寄せることもしない（届くたびに飛ぶ、手当てがない時の見え方にする）
    if (m_predictionMode == RemotePrediction::Mode::None) return target;

    // 補正を始めてからの時間（補正を始める前の時刻なら負になり、古い動きを巻き戻した位置になる）
    const float elapsedSec = static_cast<float>(DiffMs(localMs, m_blendStartLocalMs)) / 1000.0f;
    const float extendSec = std::min(elapsedSec, BLEND_SEC);
    const float blendRatio = std::clamp(elapsedSec / BLEND_SEC, 0.0f, 1.0f);

    Motion render;

    // 速度は古い動きから新しい動きへ徐々に切り替える
    render.velX = std::lerp(m_blendStart.velX, target.velX, blendRatio);
    render.velZ = std::lerp(m_blendStart.velZ, target.velZ, blendRatio);
    render.yawRateDeg = std::lerp(m_blendStart.yawRateDeg, target.yawRateDeg, blendRatio);

    // 古い動きをそのまま延ばした位置から、予測した位置へ寄せる
    const float extendedPosX = m_blendStart.posX + render.velX * extendSec;
    const float extendedPosZ = m_blendStart.posZ + render.velZ * extendSec;
    const float extendedYawDeg = m_blendStart.yawDeg + render.yawRateDeg * extendSec;

    render.posX = std::lerp(extendedPosX, target.posX, blendRatio);
    render.posY = std::lerp(m_blendStart.posY, target.posY, blendRatio);
    render.posZ = std::lerp(extendedPosZ, target.posZ, blendRatio);
    render.yawDeg = MathUtility::WrapDegrees(
        extendedYawDeg + MathUtility::ShortestAngleDeltaDeg(extendedYawDeg, target.yawDeg) * blendRatio);
    return render;
}

TransformData RemoteCarDrive::MakeWorldTransform(const Motion& motion) const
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

TransformData RemoteCarDrive::MakePoseAt(float posX, float posY, float posZ, float yawDeg) const
{
    Motion motion;
    motion.posX = posX;
    motion.posY = posY;
    motion.posZ = posZ;
    motion.yawDeg = yawDeg;
    return MakeWorldTransform(motion);
}
