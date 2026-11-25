/**
 * @file RemoteCarCollision.h
 * @brief 自車と他車の当たり判定を行い、自車にだけ反応を適用する
 * @details
 * 各プレイヤーが自分の画面の位置関係で、自分の車だけを押し戻す。
 * 相手の通知を待たないので、回線の遅れやロスで衝突の手応えが変わらない。
 * 状態を持たない計算なので、クラスにせず関数にしている。
 */
#pragma once
#include "Engine/Utility/TransformData.h"
#include "Engine/Object/Component.h"
#include "Game/RemoteCar/RemoteCarManager.h"

class CarController;

namespace RemoteCarCollision
{
    /**
     * @brief 自車と他車の当たり判定を行い、自車を押し戻す（物理の1ステップごとに呼ぶ）
     * @details
     * 他車は、このステップが表す時刻まで先読みし直した位置で判定する。
     * フレームの頭で求めた位置を使うと、自車より最大1ステップ未来の他車とぶつかることになり、
     * そのずれがフレームの区切り方で毎回変わる（同じぶつかり方でも、弾かれ方が変わってしまう）
     * @param localCar 自車
     * @param localPose 自車の姿勢（物理側。このステップを進めた後のもの）
     * @param remoteCars 他車の一覧（読むだけ）
     * @param step このステップの時間と、表す時刻
     */
    void Resolve(CarController& localCar, const TransformData& localPose,
        const RemoteCarManager::CarMap& remoteCars, const FixedStepInfo& step);
}