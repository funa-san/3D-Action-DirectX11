/**
 * @file IConnectionStatus.h
 * @brief サーバーとの接続の様子を読む窓口（インターフェース）
 * @details
 * 「切れた」「入室を断られた」のお知らせを出すためだけに使う。
 * 前はレース用（IRaceNetwork）とロビー用（ILobbyNetwork）の両方に入っていたが、
 * レースの判定やアイテムには要らないので分けた（インターフェース分離の原則）。
 * 偽物のレースの通信も、これを実装しなくて済む
 */
#pragma once
#include "NetworkPacket.h"

enum class ConnectionState;

class IConnectionStatus
{
public:
    virtual ~IConnectionStatus() = default;

    virtual ConnectionState GetConnectionState() const = 0; ///< 接続状態
    virtual JoinRejectReason GetRejectReason() const = 0;   ///< 入室を断られた理由
};
