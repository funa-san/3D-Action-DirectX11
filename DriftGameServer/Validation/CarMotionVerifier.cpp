#include "Validation/CarMotionVerifier.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

bool CarMotionVerifier::Result::IsLarge() const
{
    return outcome == Outcome::Compared && IsLargeGap(positionGap, velocityGap, yawGapDeg);
}

CarPhysicsState CarMotionVerifier::ToPhysicsState(const PacketCarUpdate& packet)
{
    // 16bit の整数から戻すので、どんなバイト列が届いても有限の値になる
    const CarStateValues values = DequantizeCarState(packet.state);

    CarPhysicsState state;
    state.posX = values.posX;
    state.posZ = values.posZ;
    state.yawDeg = values.rotY; // -180〜180 に畳まれているが、物理は sin・cos にしか使わないので同じ向きになる
    state.velX = values.velX;   // パケットも物理も 1フレームあたり
    state.velZ = values.velZ;
    return state;
}

CarInputState CarMotionVerifier::ToInput(const PacketCarUpdate& packet)
{
    CarInputState input;
    input.accel = DecodeInputAxis(packet.accelInput);
    input.turn = DecodeInputAxis(packet.turnInput);
    input.handbrake = packet.flags.isHandbrake == 1;
    input.boost = packet.flags.isBoosting == 1;
    input.spin = packet.flags.isSpinning == 1;
    return input;
}

void CarMotionVerifier::SetAnchor(ClientRecord& record, const PacketCarUpdate& packet,
    const CarPhysicsState& state, const CarInputState& input)
{
    record.hasSample = true;
    record.sequence = packet.sequence;
    record.stateTimeMs = packet.sendTimeMs;
    record.state = state;
    record.input = input;
    record.isOnRoad = packet.flags.isOnRoad == 1;
}

CarMotionVerifier::Result CarMotionVerifier::Observe(
    const PacketCarUpdate& packet, std::span<const uint8_t> roomMates, const CarPhysicsParams* params)
{
    const uint8_t id = packet.header.clientId;
    ClientRecord& record = m_clients[id];

    const CarPhysicsState reported = ToPhysicsState(packet);
    CarInputState input = ToInput(packet);

    Result result;
    const auto finish = [&record, &result](Outcome outcome)
        {
            result.outcome = outcome;
            ++record.counts[static_cast<size_t>(outcome)];

            // 比べなかった件（他車の近く・ロスなど）でも、疑っている間は中継しない。判定は比べた件だけで進める
            result.suspicion = record.suspicion;
            result.isSuspected = record.isSuspected;
            if (record.isSuspected) ++record.suspectedPackets;
            return result;
        };

    // 連番も時刻も 32bit で一周するので、引き算してから符号付きにして前後を決める
    if (record.hasSample && static_cast<int32_t>(packet.sequence - record.sequence) <= 0) return finish(Outcome::OutOfOrder);

    // ダッシュとスピンのフラグを、サーバーが知っているアイテムの結果と突き合わせる（届いた順に1回ずつ）。
    // 持っていないダッシュは、ダッシュ無しで計算し直す（起点の操作にも、認めた値を残す）
    const EffectLedger::Check effects = m_effects.Inspect(id, packet.sendTimeMs, input.boost, input.spin);
    if (!effects.boostAllowed) input.boost = false;

    if (!record.hasSample)
    {
        SetAnchor(record, packet, reported, input);
        record.firstStateTimeMs = packet.sendTimeMs;
        return finish(Outcome::FirstSample);
    }

    const int32_t elapsedMs = static_cast<int32_t>(packet.sendTimeMs - record.stateTimeMs);
    const int steps = static_cast<int>(std::lround(static_cast<float>(elapsedMs) / STEP_MS));
    if (steps <= 0) return finish(Outcome::SameStep);

    const CarPhysicsState anchor = record.state;
    const CarInputState anchorInput = record.input;
    const bool anchorOnRoad = record.isOnRoad;
    const uint32_t anchorTimeMs = record.stateTimeMs;

    // ここから先は、比べても比べなくても起点を置き直す（次のパケットは、この状態から計算し直す）
    SetAnchor(record, packet, reported, input);
    result.steps = steps;
    result.elapsedMs = elapsedMs;
    result.anchorInput = anchorInput;
    result.anchorOnRoad = anchorOnRoad;

    if (packet.flags.isFinished == 1) return finish(Outcome::Finished);
    if (params == nullptr) return finish(Outcome::UnknownParams);
    if (steps > MAX_COMPARE_STEPS) return finish(Outcome::Gap);
    if (IsNearOtherCar(id, packet.sendTimeMs, anchor, reported, roomMates)) return finish(Outcome::NearOtherCar);

    // スピンの知らせ（RUDP）が、車の状態より遅れて届くことがある。確かめられないうちは比べない
    // （スピンは遅くなるだけなので、嘘をついても得をしない。比べると、知らせが遅れた正直な人が疑われる）。
    // 間のステップは起点の操作で計算するので、起点のスピンも今の時点で確かめ直す（その後に知らせが届いていればよい）
    const bool anchorSpinConfirmed = !anchorInput.spin || m_effects.IsSpinConfirmed(id, anchorTimeMs);
    if ((input.spin && !effects.spinConfirmed) || !anchorSpinConfirmed) return finish(Outcome::UnconfirmedSpin);

    // 間のステップは起点の操作のまま（送り手は、操作が大きく変わったらすぐ送るため）。
    // 最後の1ステップだけは、届いた状態を計算した時の操作（パケットの操作はそのステップのもの）。
    // 道の上かは、そのステップを始める位置からサーバーが決める（境目の近くだけ申告を使う）
    CarPhysicsState simulated = anchor;
    for (int i = 0; i < steps; ++i)
    {
        const bool isLast = (i == steps - 1);
        const bool declaredOnRoad = isLast ? (packet.flags.isOnRoad == 1) : anchorOnRoad;
        const bool onRoad = DecideOnRoad(simulated.posX, simulated.posZ, declaredOnRoad);
        if (onRoad != declaredOnRoad) ++result.roadOverrides;

        simulated = CarPhysicsCore::Step(*params, simulated, isLast ? input : anchorInput, onRoad, STEP_SEC);
    }
    result.boostDenied = effects.boostDenied;
    if (effects.boostDenied) ++record.boostDenied;
    record.roadOverrides += result.roadOverrides;

    result.positionGap = std::hypot(simulated.posX - reported.posX, simulated.posZ - reported.posZ);
    result.velocityGap = std::hypot(simulated.velX - reported.velX, simulated.velZ - reported.velZ);
    // 向きは送る時に -180〜180 に畳んでいるので、差も畳んでから大きさを見る
    float yawDiff = std::fmod(simulated.yawDeg - reported.yawDeg, 360.0f);
    if (yawDiff > 180.0f) yawDiff -= 360.0f;
    else if (yawDiff < -180.0f) yawDiff += 360.0f;
    result.yawGapDeg = std::abs(yawDiff);

    record.positionGaps.push_back(result.positionGap);
    record.velocityGaps.push_back(result.velocityGap);
    record.yawGaps.push_back(result.yawGapDeg);
    UpdateSuspicion(record, result, packet.sendTimeMs);
    return finish(Outcome::Compared);
}

void CarMotionVerifier::UpdateSuspicion(ClientRecord& record, Result& result, uint32_t stateTimeMs)
{
    // 漏れてから足す（大きなずれが1件だけなら、次に比べた時から減っていく）
    record.suspicion = (std::max)(0.0f, record.suspicion - SUSPICION_LEAK_PER_COMPARE);
    if (IsLargeGap(result.positionGap, result.velocityGap, result.yawGapDeg))
    {
        record.suspicion = (std::min)(SUSPICION_MAX, record.suspicion + SUSPICION_PER_LARGE_GAP);
        ++record.largeGaps;
    }
    record.suspicionMax = (std::max)(record.suspicionMax, record.suspicion);

    if (!record.isSuspected && record.suspicion >= SUSPICION_LIMIT)
    {
        record.isSuspected = true;
        ++record.suspectedTimes;
        record.isLocked = (record.suspectedTimes >= SUSPECTED_TIMES_TO_LOCK);
        result.transition = record.isLocked ? Transition::Locked : Transition::Suspected;
        if (record.firstSuspectedAfterMs < 0)
        {
            record.firstSuspectedAfterMs = static_cast<int32_t>(stateTimeMs - record.firstStateTimeMs);
        }
    }
    else if (record.isSuspected && !record.isLocked && record.suspicion <= SUSPICION_RELEASE)
    {
        record.isSuspected = false;
        result.transition = Transition::Cleared;
    }
}

bool CarMotionVerifier::DecideOnRoad(float posX, float posZ, bool declared) const
{
    if (m_centerLine == nullptr) return declared;

    const float distance = CourseRoad::DistanceToCenterLine(*m_centerLine, posX, posZ);
    if (distance >= CourseRoad::ON_ROAD_DISTANCE + ROAD_EDGE_MARGIN) return false; // はっきりダート
    if (distance < CourseRoad::ON_ROAD_DISTANCE - ROAD_EDGE_MARGIN) return true;   // はっきり道の上
    return declared;
}

bool CarMotionVerifier::IsNearOtherCar(uint8_t id, uint32_t stateTimeMs, const CarPhysicsState& before,
    const CarPhysicsState& after, std::span<const uint8_t> roomMates) const
{
    const float nearSq = NEAR_CAR_DISTANCE * NEAR_CAR_DISTANCE;
    const auto isNear = [nearSq](const CarPhysicsState& a, const CarPhysicsState& b)
        {
            const float dx = a.posX - b.posX;
            const float dz = a.posZ - b.posZ;
            return dx * dx + dz * dz < nearSq;
        };

    for (const uint8_t mate : roomMates)
    {
        if (mate == id) continue;
        const ClientRecord& other = m_clients[mate];
        if (!other.hasSample) continue;

        // 他車の最後の位置が、比べる区間と同じ頃のものでなければ使わない（止まっている人の古い位置で、いつまでも飛ばさない）
        const int32_t ageMs = static_cast<int32_t>(stateTimeMs - other.stateTimeMs);
        if (std::abs(ageMs) > NEIGHBOR_FRESH_MS) continue;

        // 他車の位置を、比べる状態と同じ時刻まで速度で進める（並んで走る車は、時刻がずれると前後に離れて見える）
        CarPhysicsState otherNow = other.state;
        const float aheadSteps = static_cast<float>(ageMs) / STEP_MS;
        otherNow.posX += other.state.velX * aheadSteps;
        otherNow.posZ += other.state.velZ * aheadSteps;

        // 区間の始まりと終わりのどちらかで近ければ、その間にぶつかったかもしれない
        if (isNear(otherNow, before) || isNear(otherNow, after)) return true;
    }
    return false;
}

void CarMotionVerifier::ResetClient(uint8_t id)
{
    m_clients[id] = ClientRecord{};
    m_effects.ResetClient(id);
}

float CarMotionVerifier::Percentile(std::vector<float> values, float ratio)
{
    if (values.empty()) return 0.0f;
    const size_t index = (std::min)(values.size() - 1, static_cast<size_t>(ratio * static_cast<float>(values.size())));
    std::nth_element(values.begin(), values.begin() + static_cast<std::ptrdiff_t>(index), values.end());
    return values[index];
}

CarMotionVerifier::Summary CarMotionVerifier::Summarize(uint8_t id) const
{
    const ClientRecord& record = m_clients[id];

    Summary summary;
    summary.counts = record.counts;
    summary.largeGaps = record.largeGaps;
    summary.suspicionMax = record.suspicionMax;
    summary.suspectedTimes = record.suspectedTimes;
    summary.suspectedPackets = record.suspectedPackets;
    summary.firstSuspectedAfterMs = record.firstSuspectedAfterMs;
    summary.isLocked = record.isLocked;
    summary.boostDenied = record.boostDenied;
    summary.roadOverrides = record.roadOverrides;
    summary.positionP50 = Percentile(record.positionGaps, 0.50f);
    summary.positionP95 = Percentile(record.positionGaps, 0.95f);
    summary.positionP99 = Percentile(record.positionGaps, 0.99f);
    summary.velocityP95 = Percentile(record.velocityGaps, 0.95f);
    summary.yawP50 = Percentile(record.yawGaps, 0.50f);
    summary.yawP95 = Percentile(record.yawGaps, 0.95f);
    for (const float gap : record.yawGaps) summary.yawMax = (std::max)(summary.yawMax, gap);

    for (const float gap : record.positionGaps)
    {
        summary.positionMax = (std::max)(summary.positionMax, gap);

        constexpr float BOUNDS[] = { 1.0f, 5.0f, 20.0f, 50.0f, 100.0f };
        size_t bucket = 0;
        while (bucket < std::size(BOUNDS) && gap >= BOUNDS[bucket]) ++bucket;
        ++summary.positionBuckets[bucket];
    }
    for (const float gap : record.velocityGaps)
    {
        summary.velocityMax = (std::max)(summary.velocityMax, gap);
    }
    return summary;
}

const char* CarMotionVerifier::ToName(Outcome outcome)
{
    switch (outcome)
    {
    case Outcome::Compared:      return "compared";
    case Outcome::FirstSample:   return "first";
    case Outcome::OutOfOrder:    return "out-of-order";
    case Outcome::SameStep:      return "same-step";
    case Outcome::Gap:           return "gap";
    case Outcome::NearOtherCar:  return "near-car";
    case Outcome::Finished:      return "finished";
    case Outcome::UnknownParams: return "unknown-params";
    case Outcome::UnconfirmedSpin: return "unconfirmed-spin";
    default:                     return "?";
    }
}

std::string CarMotionVerifier::FormatSummary(uint8_t id, const Summary& summary)
{
    std::string line = "[Resim] Client " + std::to_string(id) + ":";
    for (size_t i = 0; i < summary.counts.size(); ++i)
    {
        if (summary.counts[i] == 0) continue;
        line += " " + std::string(ToName(static_cast<Outcome>(i))) + "=" + std::to_string(summary.counts[i]);
    }

    char text[320];
    std::snprintf(text, sizeof(text),
        " | pos p50 %.2f p95 %.2f p99 %.2f max %.1f | vel p95 %.3f max %.2f | yaw p50 %.3f p95 %.3f max %.2f deg"
        " | pos <1:%d <5:%d <20:%d <50:%d <100:%d >=100:%d",
        summary.positionP50, summary.positionP95, summary.positionP99, summary.positionMax,
        summary.velocityP95, summary.velocityMax,
        summary.yawP50, summary.yawP95, summary.yawMax,
        summary.positionBuckets[0], summary.positionBuckets[1], summary.positionBuckets[2],
        summary.positionBuckets[3], summary.positionBuckets[4], summary.positionBuckets[5]);
    line += text;

    std::snprintf(text, sizeof(text), " | large %d suspicion max %.1f suspected %d times (%d packets not relayed",
        summary.largeGaps, summary.suspicionMax, summary.suspectedTimes, summary.suspectedPackets);
    line += text;
    if (summary.firstSuspectedAfterMs >= 0)
    {
        std::snprintf(text, sizeof(text), ", first after %.1f s", static_cast<float>(summary.firstSuspectedAfterMs) / 1000.0f);
        line += text;
    }
    if (summary.isLocked) line += ", locked for the race";
    line += ")";

    std::snprintf(text, sizeof(text), " | boost without dash %d | road claims overridden %d steps",
        summary.boostDenied, summary.roadOverrides);
    line += text;
    return line;
}
