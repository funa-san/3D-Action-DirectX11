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

/**
 * @brief 1回の計測を1行にまとめて CSV に足す（ファイルが無ければ見出しの行から作る）
 * @details 海外のサーバーと、家の中で同じ遅れを再現した時の数字を、同じ表に並べて比べるために使う
 * @return 書けたら true（options.csvPath が空なら何もせず true）
 */
bool AppendRunCsv(const std::vector<std::unique_ptr<BotClient>>& bots, const BotOptions& options, uint32_t elapsedMs, bool passed);

/**
 * @brief 計測値を時刻つきで全部 CSV に書く（上書き）
 * @details RTT が時間とともにどう揺れたか、ロスがまとまって来たかを、グラフで見るために使う
 * @return 書けたら true（options.samplesPath が空なら何もせず true）
 */
bool WriteSamplesCsv(const std::vector<std::unique_ptr<BotClient>>& bots, const BotOptions& options);
