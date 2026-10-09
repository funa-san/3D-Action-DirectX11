/**
 * @file RaceResult.h
 * @brief サーバーが決めた着順（ゲームの型）
 * @details 通信の層がパケットからこの型に直して渡す。RaceManager はパケットの形を知らない
 */
#pragma once
#include <cstdint>
#include <optional>
#include <vector>

struct RaceResult
{
    /// @brief 1人分
    struct Entry
    {
        uint8_t clientId = 0;                 ///< プレイヤーのID
        std::optional<uint32_t> finishTimeMs; ///< ゴールタイム（未完走なら空）
    };

    std::vector<Entry> entries; ///< 1位から順
};