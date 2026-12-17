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
    CarPhysicsParams MakeParams();

    /// @brief 同じ操作のまま、固定 60Hz の物理を何ステップか進める（持ち主の PC で車が走るのと同じ）
    CarPhysicsState Run(const CarPhysicsParams& params, CarPhysicsState state,
        const CarInputState& input, bool isOnRoad, int steps);
}
