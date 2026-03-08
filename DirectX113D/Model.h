#pragma once
#include <d3d11.h>
#include <string>
#include <vector>
#include <DirectXMath.h>
#include "Vertex.h"

class Model
{
public:
	// メッシュごとのデータをまとめる構造体
	struct Mesh
	{
		ID3D11Buffer* vertexBuffer = nullptr;
		ID3D11Buffer* indexBuffer = nullptr;
		ID3D11ShaderResourceView* textureSRV = nullptr; // 各部位のテクスチャ
		UINT indexCount = 0;

		void Release() {
			if (vertexBuffer) vertexBuffer->Release();
			if (indexBuffer)  indexBuffer->Release();
			if (textureSRV)   textureSRV->Release();
			vertexBuffer = nullptr; indexBuffer = nullptr; textureSRV = nullptr;
		}
	};

private:
	// メッシュのリスト
	std::vector<Mesh> m_meshes;

	// シェーダーや定数バッファ
	ID3D11Buffer* m_pConstantBuffer = nullptr;
	ID3D11VertexShader* m_pVertexShader = nullptr;
	ID3D11PixelShader* m_pPixelShader = nullptr;
	ID3D11InputLayout* m_pInputLayout = nullptr;
	ID3D11SamplerState* m_pSamplerState = nullptr;

	bool LoadAssimp(ID3D11Device* device, const std::string& filepath);

public:
	Model() = default;
	~Model();

	// モデルの初期化
	bool Init(ID3D11Device* device, const std::string& filepath);
	// 描画
	void Draw(ID3D11DeviceContext* context);

	void UpdateConstantBuffer(ID3D11DeviceContext* context, DirectX::XMMATRIX world, DirectX::XMMATRIX view, DirectX::XMMATRIX proj);

	HRESULT LoadShader(ID3D11Device* device);

	template <typename T>
	void SafeRelease(T*& p)
	{
		if (p)
		{
			p->Release();
			p = nullptr;
		}
	}
};