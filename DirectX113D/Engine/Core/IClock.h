/**
 * @file IClock.h
 * @brief 今の時刻を読む窓口（インターフェース）と、本物の時計
 * @details
 * レースの部品は時計を直接読まず、この窓口から読む（依存性逆転の原則）。
 * テストでは決めた時刻を返す偽物を渡せば、「GO の 3 秒前」「GO を過ぎて 5 秒」のような場面を、待たずにその場で作れる。
 * 時刻は 32bit で一周するので、必ず差で比べる（NetworkClock と同じ決まり）
 */
#pragma once
#include "Engine/Platform/NetworkClock.h"

#include <cstdint>

/**
 * @class IClock
 * @brief 今の時刻を読む窓口（本物は SystemClock、テストでは FakeClock）
 */
class IClock
{
public:
    /// @brief 派生クラスを基底クラスのポインタで扱うので、仮想にする
    virtual ~IClock() = default;

    /// @brief 今のローカル時刻（ミリ秒）
    virtual uint32_t NowMs() const = 0;
};

/// @brief 本物の時計（NetworkClock をそのまま読む）
class SystemClock : public IClock
{
public:
    uint32_t NowMs() const override { return NetworkClock::NowMs(); }
};
