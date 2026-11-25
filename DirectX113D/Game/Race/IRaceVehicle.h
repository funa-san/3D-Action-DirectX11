/**
 * @file IRaceVehicle.h
 * @brief レースに参加する車の共通インターフェース
 * @details 自車と他車を区別せずに順位を計算するために使う
 */
#pragma once
#include <cstdint>

class IRaceVehicle
{
public:
    virtual ~IRaceVehicle() = default;

    /// @brief スタートからの進行度（周回数単位。RACE_LAP_COUNT に届いたらゴール）
    virtual float GetRaceProgress() const = 0;

    /// @brief 車の持ち主のID
    virtual uint8_t GetId() const = 0;

    /// @brief 完走したか
    virtual bool IsFinished() const = 0;
};