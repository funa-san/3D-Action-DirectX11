/**
 * @file RaceRules.h
 * @brief クライアントとサーバーで共有するレースの決まり
 * @details パケットの形とは別の話なので、NetworkPacket.h から分けている（ゲームのルールはパケットを知らずに読める）
 */
#pragma once

 /// @brief レースの周回数（進行度がこの値に届いたらゴール。サーバーも同じ値で確かめる）
constexpr int RACE_LAP_COUNT = 3;