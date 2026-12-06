/**
 * @file ItemEvents.h
 * @brief アイテムで起きたことの知らせ（RaceItemController が知らせ、リプレイの記録などが受け取る）
 * @details
 * RaceItemController は、誰が受け取るかを知らずに知らせるだけ。
 * 受け手を増やす時（効果音・演出など）は、受け手の側で Subscribe するだけでよく、RaceItemController は変えない。
 * 知らせは、取ったかの判定や車のスピンには使わない（それは結果を変えるので、RaceItemController が直接行う）。
 */
#pragma once
#include "Engine/Core/EventQueue.h"
#include "Domain/Item/ItemOutcome.h"

#include <cstdint>
#include <string_view>

/// @brief 自分の車がアイテムの箱に触れた（仮に取った表示にした）
struct ItemBoxTouched
{
    static constexpr std::string_view NAME = "ItemBoxTouched"; ///< 配った内容を書き出す時の名前
    uint8_t boxId = 0;         ///< 触れた箱
    uint32_t touchLocalMs = 0; ///< 触れたローカル時刻（物理のステップの中で補間した値）
};

/// @brief アイテムの取り合いの結果が決まった（オンラインはサーバーから届いた時、ソロはその場で決めた時）
struct ItemOutcomeDecided
{
    static constexpr std::string_view NAME = "ItemOutcomeDecided"; ///< 配った内容を書き出す時の名前
    ItemOutcome outcome;          ///< 結果
    uint32_t decidedLocalMs = 0;  ///< 結果が届いた（決まった）ローカル時刻
};

/// @brief アイテムの知らせをためて配る入れ物（持ち主は GameScene）
using ItemEventQueue = EventQueue<ItemBoxTouched, ItemOutcomeDecided>;
