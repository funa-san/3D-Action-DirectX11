/**
 * @file RoomListUI.h
 * @brief ロビーで部屋を選ぶ一覧を、画面中央に表示する
 * @details 通知（NetworkNoticeUI）と同じく ImGui の窓で描くので、リリースビルドでも出る。どの行を選ぶかはロビーが決め、ここは描くだけ
 */
#pragma once
#include "MultiplayerManager.h"

#include <array>
#include <optional>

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

    /**
     * @brief 部屋の一覧の窓を描く（ImGui のフレーム内で呼ぶこと）
     * @param rooms 部屋の一覧（まだ届いていなければ空）
     * @param cursor 選んでいる行（0 = おまかせ、1〜ROOM_COUNT = 部屋）
     * @param isEntering 部屋に入る返事を待っているか
     */
    void Draw(const std::optional<std::array<RoomSummary, ROOM_COUNT>>& rooms, int cursor, bool isEntering);
}
