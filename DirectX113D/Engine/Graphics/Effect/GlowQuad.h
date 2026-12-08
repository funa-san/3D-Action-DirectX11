/**
 * @file GlowQuad.h
 * @brief 光の板1枚（ランプの光など）
 */
#pragma once
#include <DirectXMath.h>

/// @brief 中心がいちばん明るく、縁へ向かって消える、光の板1枚
struct GlowQuad
{
    DirectX::XMFLOAT3 center = { 0.0f, 0.0f, 0.0f }; ///< 中心（ワールド）
    DirectX::XMFLOAT3 right = { 0.0f, 0.0f, 0.0f };  ///< 中心から右の縁まで（長さが横の半径）
    DirectX::XMFLOAT3 up = { 0.0f, 0.0f, 0.0f };     ///< 中心から上の縁まで（長さが縦の半径）
    DirectX::XMFLOAT3 color = { 0.0f, 0.0f, 0.0f };  ///< 足す光の色（1 を超えるとブルームでにじむ）
};
