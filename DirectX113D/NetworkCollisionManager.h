#pragma once
#include "TransformData.h"
#include "MultiplayerManager.h"

// 前方宣言
class CarController;

/**
 * @class NetworkCollisionManager
 * @brief オンライン上の他車と自車の当たり判定・物理挙動を管理するクラス
 * @details
 * MultiplayerManager（通信）から物理演算の責務を剥がし、単一責任の原則を満たすために新設。
 * OBB同士の衝突判定と、ノックバック（めり込み解消）の適用を担当します。
 */
class NetworkCollisionManager
{
public:
    /**
     * @brief 自車と他車（複数）の当たり判定を行い、結果を適用する
     * @param localCar 自車のコントローラー（ノックバック適用用）
     * @param localOffset 自車の現在の座標・姿勢データ
     * @param networkManager 通信マネージャーへの参照（ヒットイベント送信と他車リスト取得用）
     */
    static void ResolveCollisions(CarController* localCar, const TransformData& localOffset, MultiplayerManager& networkManager);
};