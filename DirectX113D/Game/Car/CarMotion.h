/**
 * @file CarMotion.h
 * @brief 車を「動かす部品」と「見た目の部品」の間の約束
 * @details
 * 見た目の部品（CarModelComponent）は、動かしているのが物理なのか、受信した状態なのか、
 * 展示の回転台なのかを知らない。姿勢・速さ・ハンドルの角度を受け取る。
 */
#pragma once
#include "Engine/Utility/TransformData.h"

 /// @brief 動かす部品が、見た目の部品に渡す状態
struct CarMotionState
{
    TransformData pose;       ///< 車体全体の姿勢（位置・向き・大きさ）
    float velocityX = 0.0f;   ///< 速度X（1/60秒あたりの移動量。タイヤの回転に使う）
    float velocityZ = 0.0f;   ///< 速度Z
    float steerDeg = 0.0f;    ///< 前輪の目標の角度（度）
    bool isHandbrake = false; ///< サイドブレーキ中か（後輪を止める）
};

/**
 * @class ICarMotionSource
 * @brief 車を動かす部品が持つ約束（同じ GameObject に付いた見た目の部品が読む）
 */
class ICarMotionSource
{
public:
    virtual ~ICarMotionSource() = default;

    /// @brief 今の車の状態
    virtual CarMotionState GetMotionState() const = 0;
};