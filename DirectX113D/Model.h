#pragma once
#include <d3d11.h>
#include <string>
#include <vector>
#include <DirectXMath.h>

#include "Vertex.h"
#include "RoadMeshGenerator.h"

struct ConstantBuffer
{
	DirectX::XMMATRIX World;
	DirectX::XMMATRIX View;
	DirectX::XMMATRIX Projection;
	DirectX::XMFLOAT4 UVScale;
};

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
		UINT startIndex = 0;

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

	ID3D11ShaderResourceView* m_pWhiteTextureSRV = nullptr;

	// 非公開の初期化補助関数
	//bool LoadAssimp(ID3D11Device* device, const std::string& filepath);
	bool LoadMyMesh(ID3D11Device* device, const std::string& filepath);
	bool CreateWhiteTexture(ID3D11Device* device);
	bool SetupCommonResources(ID3D11Device* device);
	ID3D11ShaderResourceView* LoadSRV(ID3D11Device* device, const std::string& path);

public:
	Model() = default;
	~Model();

	// モデルの初期化
	bool Init(ID3D11Device* device, const std::string& filepath);

	bool CreatePlane(ID3D11Device* device, const std::string& texturePath);

	// 描画
	void Draw(ID3D11DeviceContext* context, DirectX::XMMATRIX world, DirectX::XMMATRIX view, DirectX::XMMATRIX proj, DirectX::XMFLOAT2 uvScale);

	void UpdateConstantBuffer(ID3D11DeviceContext* context, DirectX::XMMATRIX world, DirectX::XMMATRIX view, DirectX::XMMATRIX proj);

	HRESULT LoadShader(ID3D11Device* device);

	bool CreateFromDynamicMesh(ID3D11Device* device, const std::vector<RoadVertex>& vertices, const std::vector<UINT>& indices, const std::string& texturePath = "");
	void ClearMeshes(); // 再生成時に古いメッシュを破棄するため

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