/**
 * @file LobbyState.h
 * @brief ロビーの段階（モード選択・部屋選び・待機など）
 * @details
 * 段階を進めるのは LobbyScene、段階ごとに見せ方を変えるのは LobbyUIManager。
 * 前は LobbyScene.h に置いていたため、UI がシーンを include する逆向きの依存になっていた。
 * UI の Update・Draw の引数でもあるので UI の側に置き、シーン（上）が UI（下）を読む一方向にした
 */
#pragma once

/// @brief ロビーの段階
enum class LobbyState
{
    ModeSelect,         ///< モード選択画面（ソロ/マルチロゴ表示中）
    TransitionToMulti,  ///< マルチ選択直後（ロゴ退場アニメーション中）
    RoomSelect,         ///< 部屋の一覧から入る部屋を選んでいる
    WaitingForMatch     ///< 部屋の中でマッチング待機中（プレイヤーの帯を表示中）
};
