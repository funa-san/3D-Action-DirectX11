/**
 * @file IRaceCar.h
 * @brief 周回とゴールの判定に使う自車（インターフェース）
 * @details
 * 周回・ゴール・順位の判定（RaceManager）は、自車の物理や入力（CarController）を知らず、これだけを使う。
 * 順位を比べるための IRaceVehicle（進行度・ID・完走したか）に、自車の判定に要るものを足したもの。
 * テストでは、バンパーの位置と時刻を決めて渡す偽物の車を使える
 */
#pragma once
#include "Game/Race/IRaceVehicle.h"
#include "Game/Race/RaceData.h"

#include <DirectXMath.h>
#include <cstdint>

class IRaceCar : public IRaceVehicle
{
public:
    virtual RaceData& GetRaceData() = 0;                    ///< 周回・順位・ゴールの記録
    virtual const RaceData& GetRaceData() const = 0;

    virtual DirectX::XMFLOAT3 GetPosition() const = 0;      ///< 車の中心（道路の上かを調べる）
    virtual DirectX::XMFLOAT3 GetFrontBumperPos() const = 0; ///< 前のバンパー（ゴールラインを越えたかを調べる）
    virtual DirectX::XMFLOAT3 GetOldBumperPos() const = 0;  ///< 前回の判定の時の、前のバンパー
    virtual void SetOldBumperPos(DirectX::XMFLOAT3 pos) = 0;
    virtual void SetOldPos(DirectX::XMFLOAT3 pos) = 0;      ///< 前回の判定の時の、車の中心
    virtual uint32_t GetPhysicsTimeMs() const = 0;          ///< 今の位置を計算した時刻（ゴールの瞬間を補間する）
    virtual void SetIsOnRoad(bool isOnRoad) = 0;            ///< 道路の上かを物理に伝える
};
