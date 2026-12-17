#include "Game/Bot/SoundCheckDriver.h"

#include <algorithm>
#include <cmath>

namespace
{
    constexpr float DEG_TO_RAD = CarPhysicsCore::PI / 180.0f;

    /// @brief 車体の向きに沿った成分（前が正。車の前は (-sin, -cos)）
    float AlongForward(float x, float z, float yawDeg)
    {
        const float yaw = yawDeg * DEG_TO_RAD;
        return -(x * std::sin(yaw) + z * std::cos(yaw));
    }
}

void SoundCheckDriver::Begin()
{
    m_hasAnchor = false;
    m_step = 0;
    m_driftTurn = 1.0f;
}

CarInputState SoundCheckDriver::Decide(const CarPhysicsParams& params, const CarPhysicsState& car, bool isCueing)
{
    const float forwardSpeed = AlongForward(car.velX, car.velZ, car.yawDeg);

    // まず止まる（走っている途中で始めた時）。止まった場所を基準にする
    if (!m_hasAnchor)
    {
        if (std::hypot(car.velX, car.velZ) > STOPPED_SPEED)
        {
            CarInputState stop;
            stop.accel = std::clamp(-forwardSpeed / params.acceleration, -1.0f, MAX_SILENT_ACCEL);
            return stop;
        }
        m_hasAnchor = true;
        m_anchorX = car.posX;
        m_anchorZ = car.posZ;
        m_anchorYawDeg = car.yawDeg;
        m_step = 0;
    }

    // 音を出さない bot は、その場にいるだけ。出す番になったら、リズムの初めから
    if (!isCueing)
    {
        m_step = 0;
        return ReturnInput(params, car, forwardSpeed);
    }

    const int step = m_step;
    m_step = (m_step + 1) % (ACCEL_PERIOD_STEPS + DRIFT_PERIOD_STEPS);

    CarInputState cue;
    cue.accel = CUE_ACCEL;

    if (step < ACCEL_PERIOD_STEPS)
    {
        return (step < ACCEL_CUE_STEPS) ? cue : ReturnInput(params, car, forwardSpeed);
    }

    const int driftStep = step - ACCEL_PERIOD_STEPS;
    if (driftStep == 0) m_driftTurn = -m_driftTurn;
    if (driftStep >= DRIFT_CUE_STEPS) return ReturnInput(params, car, forwardSpeed);

    if (driftStep >= DRIFT_START_STEP)
    {
        cue.handbrake = true;
        cue.turn = m_driftTurn;
    }
    return cue;
}

CarInputState SoundCheckDriver::ReturnInput(const CarPhysicsParams& params, const CarPhysicsState& car, float forwardSpeed) const
{
    CarInputState input;

    // 基準より前に出ている分に比例した速さで、バックする
    const float ahead = AlongForward(car.posX - m_anchorX, car.posZ - m_anchorZ, m_anchorYawDeg);
    const float desiredSpeed = -ahead * RETURN_RATE;
    input.accel = std::clamp((desiredSpeed - forwardSpeed) / params.acceleration, -MAX_REVERSE, MAX_SILENT_ACCEL);

    // ドリフトで変わった向きも戻す（ハンドルは、前へ進んでいる時とバックで、向きの変わり方が逆になる）
    const float yawLeft = std::remainder(m_anchorYawDeg - car.yawDeg, 360.0f);
    const float turnSign = (forwardSpeed > 0.0f) ? -1.0f : 1.0f;
    input.turn = std::clamp(yawLeft / params.turnSpeed, -1.0f, 1.0f) * turnSign;
    return input;
}
