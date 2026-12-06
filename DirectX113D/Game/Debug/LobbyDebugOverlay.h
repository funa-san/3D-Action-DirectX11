/**
 * @file LobbyDebugOverlay.h
 * @brief ロビーの開発用画面（ロビーの状態・bot・UI の配置）に渡すもの
 * @details 中身は Tools/LobbyDevPanel。作る関数は Application が登録する（DevOverlay.h）
 */
#pragma once
#include "Game/Debug/DevOverlay.h"

class LobbyUIManager;
class ILobbyNetwork;
class LocalBotManager;

/// @brief ロビーの開発用画面が見たり書き換えたりするもの（どれも持ち主はシーン）
struct LobbyDebugTargets
{
    LobbyUIManager* ui = nullptr;            ///< ロビーの UI（配置を動かす・保存する）
    const ILobbyNetwork* network = nullptr;  ///< 部屋・人数・準備の状態を読む
    const bool* isModeSelected = nullptr;    ///< モード選択が終わったか（シーンが持つ値を毎フレーム読む）
    LocalBotManager* localBots = nullptr;    ///< bot を足す・外す・回線を変える（持ち主は Application）
};

using LobbyDebugOverlay = DevOverlayFactory<LobbyDebugTargets>;
