#pragma once
#include <DirectXMath.h>

namespace MyEngine
{
	// 頂点データ構造
	struct Vertex
	{
		DirectX::XMFLOAT3 pos;    // 座標
		DirectX::XMFLOAT3 normal; // 法線
		DirectX::XMFLOAT2 uv;     // テクスチャ座標
	};

	// 定数バッファ構造体
	struct ConstantBuffer
	{
		DirectX::XMMATRIX world;
		DirectX::XMMATRIX view;
		DirectX::XMMATRIX projection;
	};
}