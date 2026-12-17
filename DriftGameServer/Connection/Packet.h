/**
 * @file Packet.h
 * @brief サーバー用のパケット定義
 * @details 共有の定義は Shared/NetworkPacket.h をそのまま使い、ここにはサーバーだけが使う値を足す
 */
#pragma once
#include <cstddef>
#include "NetworkPacket.h"

 /// @brief 1パケットの最大サイズ
constexpr size_t MAX_PACKET_SIZE = 4096;

/// @brief クライアントIDの総数
constexpr int MAX_PLAYERS = 256;