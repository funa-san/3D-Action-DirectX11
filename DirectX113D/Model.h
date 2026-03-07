#pragma once
#include <d3d11.h>
#include <string>
#include <vector>
#include "Vertex.h"

class Model
{
private:
	bool LoadAssimp(const std::string filepath,
		std::vector<MyEngine::Vertex>& outvertices,
		std::vector<unsigned int>& outindices);

	ID3D11Buffer* m_pVertexBuffer = nullptr;
	ID3D11Buffer* m_pIndexBuffer = nullptr;

	ID3D11Buffer* m_pConstantBuffer = nullptr;

	ID3D11VertexShader* m_pVertexShader = nullptr;
	ID3D11PixelShader* m_pPixelShader = nullptr;
	ID3D11InputLayout* m_pInputLayout = nullptr;

	UINT m_indexcount = 0;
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