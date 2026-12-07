/**
 * @file TireMarkSegment.h
 * @brief タイヤ痕の帯の1区切り（地面に貼る四角形1枚）
 */
#pragma once
#include <DirectXMath.h>

/// @brief タイヤ痕の帯の1区切り。前の区切りの終わりと次の始まりを同じ点にすると、切れ目なくつながる
struct TireMarkSegment
{
    DirectX::XMFLOAT3 fromLeft = {};  ///< 始まりの左端
    DirectX::XMFLOAT3 fromRight = {}; ///< 始まりの右端
    DirectX::XMFLOAT3 toLeft = {};    ///< 終わりの左端
    DirectX::XMFLOAT3 toRight = {};   ///< 終わりの右端
    float fromStrength = 0.0f;        ///< 始まりの濃さ（0〜1）
    float toStrength = 0.0f;          ///< 終わりの濃さ（0〜1）
};
