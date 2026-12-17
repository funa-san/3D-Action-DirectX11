/**
 * @file FakeClock.h
 * @brief テスト用の偽物の時計（IClock）
 * @details 本物の時計を読まず、テストが決めた時刻を返す。「GO の 3 秒前」のような場面を待たずに作れる
 */
#pragma once
#include "Engine/Core/IClock.h"

class FakeClock : public IClock
{
public:
    uint32_t nowMs = 100'000; ///< 今の時刻（テストが進める。0 だと「まだ何も無い」と区別しにくいので、ずらす）

    uint32_t NowMs() const override { return nowMs; }
};
