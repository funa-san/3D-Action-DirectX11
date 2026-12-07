/**
 * @file CarTestData.h
 * @brief 車の物理と先読みのテストで使う、車の性能と「実際に走らせる」関数
 */
#pragma once
#include "Domain/Car/CarPhysics.h"
#include "Engine/Core/FixedStepTimer.h"

namespace CarTestData
{
    /**
     * @brief 今のゲームに近い車の性能
     * @details car_physics.json は読まない（調整するたびにテストの結果が変わらないように）
     */
    inline CarPhysicsParams MakeParams()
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

    /// @brief 同じ操作のまま、固定 60Hz の物理を何ステップか進める（持ち主の PC で車が走るのと同じ）
    inline CarPhysicsState Run(const CarPhysicsParams& params, CarPhysicsState state,
        const CarInputState& input, bool isOnRoad, int steps)
    {
        for (int i = 0; i < steps; ++i)
        {
            state = CarPhysics::Step(params, state, input, isOnRoad, FixedStepTimer::STEP_SEC);
        }
        return state;
    }
}
