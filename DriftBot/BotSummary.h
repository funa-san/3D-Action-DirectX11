/**
 * @file BotSummary.h
 * @brief 全 bot の計測結果をまとめて表示し、合格かを判定する
 */
#pragma once
#include "BotClient.h"
#include "BotOptions.h"

#include <cstdint>
#include <memory>
#include <vector>

/**
 * @brief 結果を表示する
 * @details
 * 合格の条件：全員が失敗せず、決めた数のレースをすべて完走し、全員に同じ結果が届いたこと。
 * 遅れやロスの数字は合否に入れない（回線の再現の強さで変わるので、表示して人が見る）
 * @param bots 動かした bot
 * @param options 起動オプション
 * @param elapsedMs かかった時間
 * @return 合格なら true
 */
bool PrintSummary(const std::vector<std::unique_ptr<BotClient>>& bots, const BotOptions& options, uint32_t elapsedMs);
