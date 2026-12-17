#include "Game/Bot/BotDriver.h"
#include "Engine/Core/FixedStepTimer.h"
#include "ItemRules.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace
{
    /// @brief 空気抵抗（CarPhysics.cpp の AIR_RESISTANCE と同じ。速さを保つのに要るアクセルを求めるのに使う）
    constexpr float AIR_RESISTANCE = 0.98f;

    /// @brief 目標の速さとの差を、1ステップでどれだけ埋めにいくか
    constexpr float SPEED_GAIN = 0.5f;

    /// @brief ダッシュが何ステップ続くか（BOOST_DURATION_MS を物理のステップに直す）
    constexpr int BOOST_STEPS = static_cast<int>(BOOST_DURATION_MS * 60u / 1000u);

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

CarInputState BotDriver::Decide(const BotCourseLine& course, const CarPhysicsState& car, float speedScale, int boostSteps)
{
    // 選び直すまでは、同じ操作を続ける（速さに合わせたアクセルの量だけは毎ステップ求め直す）
    // ダッシュが始まった時は、全開になる前提で選び直す（ダッシュを知らずに選んだ操作のままだと、曲がり切れない）
    const bool boostStarted = (boostSteps > 0) && !m_wasBoosting;
    m_wasBoosting = (boostSteps > 0);
    if (m_hasPlan && m_stepsUntilReplan > 0 && !boostStarted)
    {
        --m_stepsUntilReplan;
        return ToInput(m_plan, car, speedScale);
    }

    // スピンの後などで止まりかけているか
    const bool isStalled = std::hypot(car.velX, car.velZ) < STALL_SPEED;

    // 今、道の端の内側にいるか。内側なら、端を越える操作は選ばない（壁）。
    // 押し出されて外にいる時は壁を外す（どの操作も越えたままになり、選べなくなるため）。外にいる分への罰で戻ってくる
    m_closestIndex = course.FindClosestIndex(car.posX, car.posZ, m_closestIndex, CLOSEST_SEARCH_RANGE);
    const bool startsInside = std::abs(course.GetLateralOffset(car.posX, car.posZ, m_closestIndex)) <= ROAD_EDGE_LIMIT;

    // 30 通りを 0.6 秒ずつ試して点を付ける
    std::array<Trial, TURNS.size() * 2 * 3> trials;
    size_t trialCount = 0;
    for (float turn : TURNS)
    {
        for (bool handbrake : { false, true })
        {
            for (Throttle throttle : { Throttle::Gas, Throttle::Coast, Throttle::Brake })
            {
                // 止まりかけの時は、アクセルを踏む操作だけから選ぶ（止まったままでは、いつまでも前へ進めない）
                if (isStalled && throttle != Throttle::Gas) continue;

                Trial& trial = trials[trialCount++];
                trial.candidate = Candidate{ turn, handbrake, throttle };
                Evaluate(course, car, trial, speedScale, boostSteps);
                if (m_hasPlan && !(trial.candidate == m_plan)) trial.score -= CHANGE_COST;
                if (handbrake) trial.score -= HANDBRAKE_COST;
            }
        }
    }

    // 点の高い順に、その後も立て直せるか（端を越えないか）を確かめ、最初に通った操作を選ぶ。
    // 立て直しの確かめは点を下げることしかしないので、通った操作より下を確かめても、それより良くはならない（ほとんど1〜2個で済む）
    std::sort(trials.begin(), trials.begin() + trialCount, [](const Trial& a, const Trial& b) { return a.score > b.score; });
    const Trial* chosen = &trials[0];
    float bestPenalized = -1.0e30f;
    for (size_t i = 0; i < trialCount; ++i)
    {
        Trial& trial = trials[i];
        if (!startsInside) break; // 外にいる時は壁を使わない（0.6 秒の点だけで選ぶ）

        const float worstEdge = (std::max)(trial.worstEdge, RecoveryWorstEdge(course, trial, speedScale, boostSteps));
        if (worstEdge <= 0.0f)
        {
            chosen = &trial;
            break;
        }

        // どれも越える時（押される・スピンの直後など）は、越える量が一番少ない操作を選ぶ
        const float penalized = trial.score - EDGE_BARRIER - OFF_ROAD_WEIGHT * worstEdge * static_cast<float>(HORIZON_STEPS);
        if (penalized > bestPenalized)
        {
            bestPenalized = penalized;
            chosen = &trial;
        }
    }
    const Candidate best = chosen->candidate;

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

void BotDriver::Evaluate(const BotCourseLine& course, const CarPhysicsState& car, Trial& trial, float speedScale, int boostSteps) const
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
    float worstEdge = -1.0e30f; // 端を一番越えた量（負なら越えていない）
    for (int step = 0; step < HORIZON_STEPS; ++step)
    {
        // 自分の車と同じ式で進める（bot は道の上を走っていることにしているので、ここも道の上として試す）
        // ダッシュ中はアクセルが全開に固定される（CarPhysics::Step が boost を見る）ので、それも同じように試す
        CarInputState input = ToInput(trial.candidate, state, speedScale);
        input.boost = (step < boostSteps);
        state = CarPhysics::Step(m_params, state, input, true, FixedStepTimer::STEP_SEC);
        index = course.FindClosestIndex(state.posX, state.posZ, index, CLOSEST_SEARCH_RANGE);

        // 道の端に近づいたら大きく減点、走る線から離れたら少し減点
        const float lateral = course.GetLateralOffset(state.posX, state.posZ, index);
        const float overEdge = std::abs(lateral) - ROAD_SAFE_HALF_WIDTH;
        if (overEdge > 0.0f) score -= offRoadWeight * overEdge;
        score -= laneWeight * std::abs(lateral - m_laneOffset);
        worstEdge = (std::max)(worstEdge, std::abs(lateral) - ROAD_EDGE_LIMIT);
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

    trial.score = score;
    trial.worstEdge = worstEdge;
    trial.endState = state;
    trial.endIndex = index;
    trial.endCornerSpeed = cornerSpeed;
}

float BotDriver::RecoveryWorstEdge(const BotCourseLine& course, const Trial& trial, float speedScale, int boostSteps) const
{
    // 試した後の状態から、立て直しの運転で走らせる（その先で曲がり切れない操作を選ばないため）
    CarPhysicsState state = trial.endState;
    int index = trial.endIndex;
    float cornerSpeed = trial.endCornerSpeed;
    float worstEdge = -1.0e30f;
    for (int step = 0; step < RECOVERY_STEPS; ++step)
    {
        if (step > 0 && step % CORNER_SPEED_REFRESH_STEPS == 0) cornerSpeed = CornerSpeedAhead(course, index, speedScale);
        CarInputState input = RecoveryInput(course, state, index, speedScale, cornerSpeed);
        input.boost = (HORIZON_STEPS + step < boostSteps);
        state = CarPhysics::Step(m_params, state, input, true, FixedStepTimer::STEP_SEC);
        index = course.FindClosestIndex(state.posX, state.posZ, index, CLOSEST_SEARCH_RANGE);
        worstEdge = (std::max)(worstEdge, std::abs(course.GetLateralOffset(state.posX, state.posZ, index)) - ROAD_EDGE_LIMIT);
    }
    return worstEdge;
}

CarInputState BotDriver::RecoveryInput(const BotCourseLine& course, const CarPhysicsState& car, int index, float speedScale, float cornerSpeed) const
{
    // 少し先の、走る線の上の点を目指す（速いほど遠くを見る）
    const float speed = std::hypot(car.velX, car.velZ);
    const float lookahead = (std::max)(speed * RECOVERY_LOOKAHEAD_FRAMES, RECOVERY_MIN_LOOKAHEAD);
    const DirectX::XMFLOAT2 target = course.FindPointAhead(index, lookahead, m_laneOffset);
    float toX = target.x - car.posX;
    float toZ = target.y - car.posZ;
    const float toLength = std::hypot(toX, toZ);
    if (toLength > 0.0001f) { toX /= toLength; toZ /= toLength; }

    // 車の前（向き＋180°）と、目指す向きのずれ（左が正。turn も +1 が左）
    const float yawRad = DirectX::XMConvertToRadians(car.yawDeg);
    const float forwardX = -std::sin(yawRad);
    const float forwardZ = -std::cos(yawRad);
    const float cross = forwardX * toZ - forwardZ * toX;
    const float dot = forwardX * toX + forwardZ * toZ;
    const float angle = std::atan2(cross, dot);

    CarInputState input;
    input.turn = std::clamp(angle / RECOVERY_FULL_TURN_RAD, -1.0f, 1.0f);
    input.handbrake = (std::abs(angle) > RECOVERY_HANDBRAKE_RAD) && (speed > STALL_SPEED);

    // 次のカーブに入れる速さを超えていればブレーキ、そうでなければ出していい速さを保つ
    Candidate hold;
    hold.throttle = (speed > cornerSpeed) ? Throttle::Brake : Throttle::Gas;
    input.accel = ToInput(hold, car, speedScale).accel;
    return input;
}

bool BotDriver::IsBoostSafe(const BotCourseLine& course, const CarPhysicsState& car, float speedScale) const
{
    // ダッシュの間（全開）と、その後の立て直しを、立て直しの運転のハンドルで走らせる
    CarPhysicsState state = car;
    int index = course.FindClosestIndex(car.posX, car.posZ, m_closestIndex, CLOSEST_SEARCH_RANGE);
    float cornerSpeed = CornerSpeedAhead(course, index, speedScale);
    for (int step = 0; step < BOOST_STEPS + RECOVERY_STEPS; ++step)
    {
        if (step > 0 && step % CORNER_SPEED_REFRESH_STEPS == 0) cornerSpeed = CornerSpeedAhead(course, index, speedScale);
        CarInputState input = RecoveryInput(course, state, index, speedScale, cornerSpeed);
        input.boost = (step < BOOST_STEPS);
        state = CarPhysics::Step(m_params, state, input, true, FixedStepTimer::STEP_SEC);
        index = course.FindClosestIndex(state.posX, state.posZ, index, CLOSEST_SEARCH_RANGE);

        // 道の端まで余裕を残せない時は使わない（ダッシュ中は先読みでもブレーキが効かないので、普段より広く余裕を取る）
        if (std::abs(course.GetLateralOffset(state.posX, state.posZ, index)) > ROAD_SAFE_HALF_WIDTH) return false;
    }
    return true;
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

// ============================================================
// 自分の車を bot と同じ運転で走らせる
// ============================================================
CourseDriveInput::CourseDriveInput(BotCourseLine course, const CarPhysicsParams& params, VelocityProvider velocity, float speedScale)
    : m_course(std::move(course))
    , m_velocity(std::move(velocity))
    , m_speedScale(std::clamp(speedScale, 0.0f, 1.0f))
{
    m_driver.SetCarParams(params);
}

CarInputState CourseDriveInput::GetInput(const TransformData* carTransform)
{
    if (!carTransform || !m_course.IsValid()) return CarInputState{};

    // 物理の状態に直す（向きは TransformData::rotY と CarPhysicsState::yawDeg が同じ度）
    CarPhysicsState car;
    car.posX = carTransform->posX;
    car.posZ = carTransform->posZ;
    car.yawDeg = carTransform->rotY;
    if (m_velocity)
    {
        const DirectX::XMFLOAT2 velocity = m_velocity();
        car.velX = velocity.x;
        car.velZ = velocity.y;
    }

    // 走り始めた位置から、走る線と進行度を数え始める
    if (!m_isReset)
    {
        m_driver.Reset(m_course, car.posX, car.posZ);
        m_isReset = true;
    }
    return m_driver.Decide(m_course, car, m_speedScale);
}

bool BotDriver::Candidate::operator==(const Candidate& other) const
{
    return turn == other.turn && handbrake == other.handbrake && throttle == other.throttle;
}
