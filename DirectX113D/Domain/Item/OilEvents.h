/**
 * @file OilEvents.h
 * @brief サーバーから届くオイルの知らせ（ゲームの型）
 * @details
 * 通信の層（OilSync）がパケットをこの形に直し、ゲームの層（OilSpots）が受け取る。
 * 両方が使うので、どちらにも属さない共有の型としてここに置く（通信の層がゲームの層を知らずに済む）。
 * 時刻は、もうローカル時刻に直してある
 */
#pragma once
#include <DirectXMath.h>
#include <cstdint>

/// @brief サーバーが知らせてきたオイル
struct OilPlacement
{
    uint16_t oilId = 0;           ///< サーバーが付けた番号
    uint8_t ownerId = 0;          ///< 置いた人
    uint8_t placeSeq = 0;         ///< 置いた人が付けた番号（自分の画面に先に出したオイルと結び付ける）
    DirectX::XMFLOAT3 pos = {};   ///< 置いた場所
    uint32_t activeLocalMs = 0;   ///< 効き始める時刻
    uint32_t expireLocalMs = 0;   ///< 消える時刻
};

/// @brief 誰かがオイルで滑ったという知らせ（サーバーが確かめたもの）
struct OilHitNotice
{
    uint8_t victimId = 0; ///< 滑った人
    uint16_t oilId = 0;   ///< 滑ったオイル
};
