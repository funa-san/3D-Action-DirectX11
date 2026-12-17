/**
 * @file RoomListUI.h
 * @brief ロビーで部屋を選ぶ一覧の、行の決まり（どの行がどの部屋か・入れるか）
 * @details 描くのは LobbyUIManager::DrawRoomList（ほかの画面と同じ、黒い斜めの板の画像で描く）。どの行を選ぶかはロビーが決める
 */
#pragma once
#include "Network/Session/ILobbyNetwork.h"

namespace RoomListUI
{
    /// @brief 一番上の行は「おまかせ」（その下に部屋が番号順に並ぶ）
    inline constexpr int AUTO_ROW = 0;

    /// @brief 行の数（おまかせ＋部屋の数）
    inline constexpr int ROW_COUNT = 1 + ROOM_COUNT;

    /**
     * @brief 行を部屋の番号に直す
     * @param row 行（0 = おまかせ、1〜ROOM_COUNT = 部屋）
     * @return 部屋の番号（おまかせなら NO_ROOM）
     */
    uint8_t ToRoomId(int row);

    /**
     * @brief その部屋に入れそうか（満員でもレース中でもない）
     * @details 最後に決めるのはサーバー。ここでは見た目と、入れないと分かっている部屋に頼まないために使う
     */
    bool CanEnter(const RoomSummary& room);
}
