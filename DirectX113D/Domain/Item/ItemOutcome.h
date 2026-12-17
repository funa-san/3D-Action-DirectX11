/**
 * @file ItemOutcome.h
 * @brief サーバーが決めたアイテムの取り合いの結果（ゲームの型）
 * @details
 * 通信の層（ItemSync）がパケットをこの形に直して渡す。時刻はもうローカル時刻に直してあるので、
 * ゲーム側はサーバー時計もパケットも知らずに使える（RemoteCarState と同じ役目）
 */
#pragma once
#include "ItemRules.h"

#include <cstdint>
#include <optional>

struct ItemOutcome
{
    uint8_t boxId = 0;                ///< 箱の番号
    std::optional<uint8_t> winnerId;  ///< 取った人（空なら「誰も取っていない」。自分の請求を受け付けなかった時に、自分にだけ届く）
    uint8_t firstArrivedId = 0;       ///< 届いた順なら取っていた人（winnerId と違えば、触った時刻で決めたことで結果が変わった）
    uint32_t respawnLocalMs = 0;      ///< 箱が戻るローカル時刻（サーバーが決めた時刻を直した値。全員の画面で同じ瞬間になる）
    ItemKind itemKind = ItemKind::Dash; ///< 取った人が手に入れたアイテム（サーバーが決める）
};