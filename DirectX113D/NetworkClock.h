/**
 * @file NetworkClock.h
 * @brief 通信で使うミリ秒時刻
 * @details 32bit で一周するため、必ず「差分」で使うこと（符号なしの引き算は一周しても正しく計算できる）
 */
#pragma once
#include <chrono>
#include <cstdint>

namespace NetworkClock
{
    inline uint32_t NowMs()
    {
        using namespace std::chrono;
        return static_cast<uint32_t>(
            duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
    }
}