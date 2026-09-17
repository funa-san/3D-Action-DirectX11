/**
 * @file NetworkCollisionManager.h
 * @brief 自車と他車の当たり判定を行い、自車にだけ反応を適用する
 * @details
 * 各プレイヤーが自分の画面の位置関係で、自分の車だけを押し戻す。
 * 相手の通知を待たないので、回線の遅れやロスで衝突の手応えが変わらない。
 */
#pragma once
#include "TransformData.h"
#include "NetworkCar.h"

#include <cstdint>
#include <memory>
#include <unordered_map>

class CarController;

class NetworkCollisionManager
{
public:
    /// @brief 他車の一覧（IDと車）
    using RemoteCarMap = std::unordered_map<uint8_t, std::unique_ptr<NetworkCar>>;

    /**
     * @brief 自車と他車の当たり判定を行い、自車を押し戻す
     * @param localCar 自車
     * @param localOffset 自車の姿勢（物理側）
     * @param remoteCars 他車の一覧（読むだけ）
     * @param stepSec 1ステップの時間（秒）
     */
    static void ResolveCollisions(CarController& localCar, const TransformData& localOffset,
        const RemoteCarMap& remoteCars, float stepSec);
};