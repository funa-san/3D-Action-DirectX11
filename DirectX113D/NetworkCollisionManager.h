/**
 * @file NetworkCollisionManager.h
 * @brief オンライン上の他車と自車の当たり判定・物理挙動を管理するクラス
 * @details
 * 通信マネージャー（MultiplayerManager）から物理演算の責務を剥がし、単一責任の原則を満たします。
 */
#pragma once
#include "TransformData.h"
#include "MultiplayerManager.h"

class CarController;

class NetworkCollisionManager
{
public:
    /**
     * @brief 自車とネットワーク上の他車の当たり判定(OBB)を行い、ノックバック等の物理演算を適用する
     * @param localCar 自車のコントローラー
     * @param localOffset 自車の現在の座標データ
     * @param networkManager 他車のリスト取得とヒットイベント動悸用の通信マネージャー
     */
    static void ResolveCollisions(CarController* localCar, const TransformData& localOffset, MultiplayerManager& networkManager);
};