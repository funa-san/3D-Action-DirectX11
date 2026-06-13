#pragma once
#include <DirectXMath.h>

namespace MyEngine
{
	// 頂点データ構造
	struct Vertex
	{
		DirectX::XMFLOAT3 pos;    // 座標
		DirectX::XMFLOAT3 normal; // 法線
		DirectX::XMFLOAT2 uv;     // テクスチャ座標z
	};

	// 定数バッファ構造体
	struct ConstantBuffer
	{
		DirectX::XMMATRIX world;
		DirectX::XMMATRIX view;
		DirectX::XMMATRIX projection;
	};

	struct MeshFileHeader
	{
		char magic[4];        // ファイル識別子
		uint32_t version;     // フォーマットのバージョン
		uint32_t vertexCount; // ファイルに入っている頂点の数
		uint32_t indexCount;  // ファイルに入っているインデックスの数
	};
}