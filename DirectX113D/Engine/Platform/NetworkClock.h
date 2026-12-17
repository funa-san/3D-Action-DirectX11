/**
 * @file NetworkClock.h
 * @brief 通信で使うミリ秒時刻
 * @details 32bit で一周するため、必ず「差分」で使うこと（符号なしの引き算は一周しても正しく計算できる）
 */
#pragma once
#include <cstdint>

namespace NetworkClock
{
    uint32_t NowMs();
}