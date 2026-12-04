/**
 * @file ItemHudState.h
 * @brief 左下のアイテムの枠と、その上のお知らせに出す中身（アイテムの側が決め、UI が描く）
 * @details
 * 前は UI（ItemHud.h）に置いていて、RaceItemController が UI に直接書き込んでいた（アイテム → UI の向きの依存）。
 * 中身を決めるのはアイテムの側なのでここに置き、UI はこれを読んで描くだけにした（UI → アイテムの一方向）。
 */
#pragma once
#include "Game/Item/ItemSlot.h"

#include <optional>

/// @brief 左下のアイテムの枠に出すもの
struct ItemView
{
    ItemSlotState state = ItemSlotState::Empty;
    float pickupRate = 0.0f; ///< 取得中のゲージ（0〜1）
    bool isBoosting = false; ///< ダッシュ中か
    ItemKind kind = ItemKind::Dash; ///< 持っているアイテム（Holding の時に使う）
};

/// @brief 「スピン！」「○P がスピン！」
struct OilNoticeView
{
    int victimSlot = 0; ///< 滑った人（何P。1始まり。0 なら自分）
};

/// @brief 「届いた順なら○P、触った時刻で○P の勝ち」
struct ItemNoticeView
{
    int winnerSlot = 0;       ///< 取った人（何P。1始まり）
    int firstArrivedSlot = 0; ///< 届いた順なら取っていた人（何P。1始まり）
};

/// @brief このフレームにアイテムの HUD へ出すもの全部
struct ItemHudState
{
    bool isVisible = false;                  ///< 枠を出すか（走っている間で、アイテムを使える時だけ）
    ItemView item;                           ///< 持ち物の様子
    std::optional<OilNoticeView> oilNotice;  ///< オイルで滑った知らせ（出さない時は nullopt）
    std::optional<ItemNoticeView> notice;    ///< 取った人のお知らせ（出さない時は nullopt）
};
