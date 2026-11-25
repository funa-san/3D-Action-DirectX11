#include "Game/Bot/BotDriver.h"
#include "Engine/Core/FixedStepTimer.h"

#include <algorithm>
#include <cmath>

namespace
{
    /// @brief 空気抵抗（CarPhysics.cpp の AIR_RESISTANCE と同じ。速さを保つのに要るアクセルを求めるのに使う）
    constexpr float AIR_RESISTANCE = 0.98f;

    /// @brief 目標の速さとの差を、1ステップでどれだけ埋めにいくか
    constexpr float SPEED_GAIN = 0.5f;

    /// @brief 道のりの差を、1周の半分で折り返す（ゴールラインをまたいでも、進んだ分を正しく出す）
    float WrapDistance(float delta, float lapLength)
    {
        if (lapLength <= 0.0f) return delta;
        if (delta > lapLength * 0.5f) delta -= lapLength;
        if (delta < -lapLength * 0.5f) delta += lapLength;
        return delta;
    }
}

void BotDriver::Reset(const BotCourseLine& course, float x, float z)
{
    // スタート位置の、中心線からの横のずれを縮めて保つ（4台が同じ線の上に重ならないように）
    m_closestIndex = course.FindClosestIndex(x, z, -1, 0);
    m_laneOffset = std::clamp(course.GetLateralOffset(x, z, m_closestIndex), -MAX_LANE_OFFSET, MAX_LANE_OFFSET);

    m_hasPlan = false;
    m_stepsUntilReplan = 0;
    m_hasProgress = false;
    UpdateProgress(course, x, z);
}

CarInputState BotDriver::Decide(const BotCourseLine& course, const CarPhysicsState& car, float speedScale)
{
    // 選び直すまでは、同じ操作を続ける（速さに合わせたアクセルの量だけは毎ステップ求め直す）
    if (m_hasPlan && m_stepsUntilReplan > 0)
    {
        --m_stepsUntilReplan;
        return ToInput(m_plan, car, speedScale);
    }

    // スピンの後などで止まりかけているか
    const bool isStalled = std::hypot(car.velX, car.velZ) < STALL_SPEED;

    // 30 通りを試して、一番点の高い操作を選ぶ
    Candidate best;
    float bestScore = -1.0e30f;
    for (float turn : TURNS)
    {
        for (bool handbrake : { false, true })
        {
            for (Throttle throttle : { Throttle::Gas, Throttle::Coast, Throttle::Brake })
            {
                // 止まりかけの時は、アクセルを踏む操作だけから選ぶ（止まったままでは、いつまでも前へ進めない）
                if (isStalled && throttle != Throttle::Gas) continue;

                const Candidate candidate{ turn, handbrake, throttle };
                float score = Evaluate(course, car, candidate, speedScale);
                if (m_hasPlan && !(candidate == m_plan)) score -= CHANGE_COST;
                if (handbrake) score -= HANDBRAKE_COST;

                if (score > bestScore)
                {
                    bestScore = score;
                    best = candidate;
                }
            }
        }
    }

    m_plan = best;
    m_hasPlan = true;
    m_stepsUntilReplan = PLAN_INTERVAL - 1;
    return ToInput(m_plan, car, speedScale);
}

CarInputState BotDriver::ToInput(const Candidate& candidate, const CarPhysicsState& car, float speedScale) const
{
    CarInputState input;
    input.turn = candidate.turn;
    input.handbrake = candidate.handbrake;

    switch (candidate.throttle)
    {
    case Throttle::Gas:
    {
        // 出していい最高速まで加速し、届いたら保つ（アクセル +1 が前進）
        const float speed = std::hypot(car.velX, car.velZ);
        const float cap = m_params.maxSpeed * std::clamp(speedScale, 0.0f, 1.0f);
        const float hold = speed * (1.0f / AIR_RESISTANCE - 1.0f);
        const float push = (hold + (cap - speed) * SPEED_GAIN) / m_params.acceleration;
        input.accel = std::clamp(push, 0.0f, 1.0f);
        break;
    }
    case Throttle::Coast:
        input.accel = 0.0f;
        break;
    case Throttle::Brake:
        input.accel = -1.0f;
        break;
    }
    return input;
}

float BotDriver::Evaluate(const BotCourseLine& course, const CarPhysicsState& car, const Candidate& candidate, float speedScale) const
{
    CarPhysicsState state = car;
    int index = m_closestIndex;
    const float startDistance = course.GetDistanceFromGoal(car.posX, car.posZ, index, CLOSEST_SEARCH_RANGE);

    // 遅い時（スピンの後など）は、道の外へ出る罰を軽くして、外へ回り込んででも走り出せるようにする
    const float startSpeed = std::hypot(car.velX, car.velZ);
    const float slowRate = std::clamp(startSpeed / OFF_ROAD_FULL_SPEED, MIN_OFF_ROAD_RATE, 1.0f);
    const float offRoadWeight = OFF_ROAD_WEIGHT * slowRate;
    const float laneWeight = LANE_WEIGHT * slowRate;

    float score = 0.0f;
    for (int step = 0; step < HORIZON_STEPS; ++step)
    {
        // 自分の車と同じ式で進める（bot は道の上を走っていることにしているので、ここも道の上として試す）
        state = CarPhysics::Step(m_params, state, ToInput(candidate, state, speedScale), true, FixedStepTimer::STEP_SEC);
        index = course.FindClosestIndex(state.posX, state.posZ, index, CLOSEST_SEARCH_RANGE);

        // 道の端に近づいたら大きく減点、走る線から離れたら少し減点
        const float lateral = course.GetLateralOffset(state.posX, state.posZ, index);
        const float overEdge = std::abs(lateral) - ROAD_SAFE_HALF_WIDTH;
        if (overEdge > 0.0f) score -= offRoadWeight * overEdge;
        score -= laneWeight * std::abs(lateral - m_laneOffset);
    }

    // どれだけ先へ進めたか（道のり）
    const float endDistance = course.GetDistanceFromGoal(state.posX, state.posZ, index, CLOSEST_SEARCH_RANGE);
    score += WrapDistance(endDistance - startDistance, course.GetLapLength());

    // 終わった時に、次のカーブに入れる速さか（0.6 秒より先で曲がり切れない操作を選ばないように）
    const float speed = std::hypot(state.velX, state.velZ);
    const float cornerSpeed = CornerSpeedAhead(course, index, speedScale);
    if (speed > cornerSpeed) score -= OVERSPEED_WEIGHT * (speed - cornerSpeed);

    // 終わった時に、進む向きがコースの向きに合っているか（速さの分だけ少し先のコースの向きと比べる）
    // ほとんど止まっている時は、車の向き（アクセルで進む向き＝向き＋180°）で比べる。
    // 速さで比べるだけだと、外を向いて止まっていれば罰が無く、止まったままが一番いい点になってしまう
    DirectX::XMFLOAT2 travelDir;
    if (speed > 1.0f)
    {
        travelDir = { state.velX / speed, state.velZ / speed };
    }
    else
    {
        const float yawRad = DirectX::XMConvertToRadians(state.yawDeg);
        travelDir = { -std::sin(yawRad), -std::cos(yawRad) };
    }
    const DirectX::XMFLOAT2 courseDir = course.FindDirectionAhead(index, (std::max)(speed, 1.0f) * 10.0f);
    const float dot = std::clamp(travelDir.x * courseDir.x + travelDir.y * courseDir.y, -1.0f, 1.0f);
    score -= HEADING_WEIGHT * std::acos(dot);
    return score;
}

float BotDriver::CornerSpeedAhead(const BotCourseLine& course, int index, float speedScale) const
{
    float allowed = m_params.maxSpeed * std::clamp(speedScale, 0.0f, 1.0f);

    // ドリフト中（サイドブレーキ）に1フレームで曲がれる角度
    //   曲がれる速さ = 1フレームに曲がれる角度 × カーブの半径
    //   d 先で v にするには、今は sqrt(v^2 + 2 × 減速 × d) まで出していい
    const float turnPerFrame = DirectX::XMConvertToRadians(m_params.turnSpeed * m_params.driftOversteer);
    const float brake = m_params.acceleration * BRAKE_MARGIN;
    for (float d = 0.0f; d <= PLAN_DISTANCE; d += PLAN_STEP)
    {
        const DirectX::XMFLOAT2 a = course.FindDirectionAhead(index, d);
        const DirectX::XMFLOAT2 b = course.FindDirectionAhead(index, d + CURVE_SAMPLE);
        const float bend = std::acos(std::clamp(a.x * b.x + a.y * b.y, -1.0f, 1.0f));
        if (bend < 1.0e-4f) continue;

        const float radius = CURVE_SAMPLE / bend;
        const float cornerSpeed = (std::max)(turnPerFrame * radius * CORNER_MARGIN, MIN_CORNER_SPEED);
        allowed = (std::min)(allowed, std::sqrt(cornerSpeed * cornerSpeed + 2.0f * brake * d));
    }
    return allowed;
}

float BotDriver::UpdateProgress(const BotCourseLine& course, float x, float z)
{
    m_closestIndex = course.FindClosestIndex(x, z, m_closestIndex, CLOSEST_SEARCH_RANGE);
    const float fromGoal = course.GetIndexFromGoal(x, z, m_closestIndex, CLOSEST_SEARCH_RANGE);
    const float fraction = fromGoal / static_cast<float>(course.GetPointCount());

    // 周回の数え方は RaceData::UpdateLap と同じ（スタートがゴールラインの手前なら -1 周目から）
    if (!m_hasProgress)
    {
        m_lap = (fraction > 0.5f) ? -1 : 0;
        m_hasProgress = true;
    }
    else if (m_lapFraction > 0.8f && fraction < 0.2f)
    {
        ++m_lap;
    }
    else if (m_lapFraction < 0.2f && fraction > 0.8f)
    {
        --m_lap;
    }

    m_lapFraction = fraction;
    m_progress = static_cast<float>(m_lap) + fraction;
    return m_progress;
}
