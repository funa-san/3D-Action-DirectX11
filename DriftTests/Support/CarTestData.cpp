#include "Support/CarTestData.h"

CarPhysicsParams CarTestData::MakeParams()
{
    CarPhysicsParams params;
    params.acceleration = 1.17f;
    params.maxSpeed = 57.5f;
    params.turnSpeed = 0.3f;
    params.normalFriction = 0.837f;
    params.driftFriction = 0.94f;
    params.handbrakeFriction = 0.967f;
    params.driftOversteer = 2.4f;
    params.handbrakeDrag = 0.995f;
    return params;
}

CarPhysicsState CarTestData::Run(const CarPhysicsParams& params, CarPhysicsState state,
    const CarInputState& input, bool isOnRoad, int steps)
{
    for (int i = 0; i < steps; ++i)
    {
        state = CarPhysics::Step(params, state, input, isOnRoad, FixedStepTimer::STEP_SEC);
    }
    return state;
}
