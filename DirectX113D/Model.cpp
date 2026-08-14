#include "Model.h"

#include <fstream>
#include <vector>
#include <iterator>
#include <filesystem>
#include <d3dcompiler.h>
#include <WICTextureLoader.h>

#pragma comment(lib, "d3dcompiler.lib")

struct BinaryMeshSubset {
	uint32_t materialIndex;
	uint32_t indexStart;
	uint32_t indexCount;
};

bool Model::LoadMyMesh(ID3D11Device* device, const std::string& filepath)
{
	std::ifstream file(filepath, std::ios::in | std::ios::binary);
	if (!file.is_open()) return false;

	// ヘッダー情報の読み込み
	uint32_t vertexCount, indexCount, materialCount, subsetCount;
	file.read(reinterpret_cast<char*>(&vertexCount), sizeof(uint32_t));
	file.read(reinterpret_cast<char*>(&indexCount), sizeof(uint32_t));
	file.read(reinterpret_cast<char*>(&materialCount), sizeof(uint32_t));
	file.read(reinterpret_cast<char*>(&subsetCount), sizeof(uint32_t));

	// マテリアル（テクスチャパス）の読み込み
	std::vector<std::string> texturePaths(materialCount);
	for (uint32_t i = 0; i < materialCount; i++) {
		uint32_t len = 0;
		file.read(reinterpret_cast<char*>(&len), sizeof(uint32_t));
		if (len > 0) {
			std::string path(len, '\0');
			file.read(&path[0], len);
			texturePaths[i] = path;
		}
	}

	// サブセット・頂点・インデックスを一気に読み込み
	std::vector<BinaryMeshSubset> subsets(subsetCount);
	file.read(reinterpret_cast<char*>(subsets.data()), subsetCount * sizeof(BinaryMeshSubset));

	std::vector<MyEngine::Vertex> vertices(vertexCount);
	file.read(reinterpret_cast<char*>(vertices.data()), vertexCount * sizeof(MyEngine::Vertex));

	std::vector<uint32_t> indices(indexCount);
	file.read(reinterpret_cast<char*>(indices.data()), indexCount * sizeof(uint32_t));
	file.close();

	// DirectXのバッファ作成（全体で1つだけ作る！）
	Microsoft::WRL::ComPtr<ID3D11Buffer> sharedVB;
	Microsoft::WRL::ComPtr<ID3D11Buffer> sharedIB;

	D3D11_BUFFER_DESC vbd = { (UINT)(sizeof(MyEngine::Vertex) * vertexCount), D3D11_USAGE_DEFAULT, D3D11_BIND_VERTEX_BUFFER, 0, 0, 0 };
	D3D11_SUBRESOURCE_DATA vd = { vertices.data(), 0, 0 };
	device->CreateBuffer(&vbd, &vd, &sharedVB);

	D3D11_BUFFER_DESC ibd = { (UINT)(sizeof(uint32_t) * indexCount), D3D11_USAGE_DEFAULT, D3D11_BIND_INDEX_BUFFER, 0, 0, 0 };
	D3D11_SUBRESOURCE_DATA id = { indices.data(), 0, 0 };
	device->CreateBuffer(&ibd, &id, &sharedIB);

	// テクスチャのロード
	std::vector<Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>> loadedSRVs(materialCount);

	for (uint32_t i = 0; i < materialCount; i++) {
		if (!texturePaths[i].empty()) {
			// フォルダの中を直接見に行くようにする
			std::string texPathStr = "Asset/Model/Texture/" + texturePaths[i];
			std::wstring wTexPath(texPathStr.begin(), texPathStr.end());

			HRESULT hr = DirectX::CreateWICTextureFromFile(device, wTexPath.c_str(), nullptr, &loadedSRVs[i]);
			if (FAILED(hr)) {
				OutputDebugStringA(("Texture Load Failed: " + texPathStr + "\n").c_str());
			}
		}
	}

	// Mesh構造体（描画単位）の構築
	for (uint32_t i = 0; i < subsetCount; i++)
	{
		Mesh mesh;

		// バッファを共有する（解放時にエラーにならないよう参照カウントを増やす）
		mesh.vertexBuffer = sharedVB;
		mesh.indexBuffer = sharedIB;
		sharedVB->AddRef();
		sharedIB->AddRef();

		mesh.startIndex = subsets[i].indexStart;
		mesh.indexCount = subsets[i].indexCount;

		// テクスチャを設定（無ければ白）
		uint32_t matIdx = subsets[i].materialIndex;
		if (matIdx < materialCount && loadedSRVs[matIdx])
		{
			mesh.textureSRV = loadedSRVs[matIdx];
		}
		else
		{
			mesh.textureSRV = m_pWhiteTextureSRV;
		}

		m_meshes.push_back(mesh);
	}

	return true;
}

bool Model::CreateWhiteTexture(ID3D11Device* device) 
{
	if (m_pWhiteTextureSRV) return true;
	D3D11_TEXTURE2D_DESC texDesc = {};
	texDesc.Width = texDesc.Height = texDesc.MipLevels = texDesc.ArraySize = 1;
	texDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
	texDesc.SampleDesc.Count = 1;
	texDesc.Usage = D3D11_USAGE_IMMUTABLE;
	texDesc.BindFlags = D3D11_BIND_SHADER_RESOURCE;

	UINT whitePixel = 0xffffffff;
	D3D11_SUBRESOURCE_DATA initData = { &whitePixel, sizeof(UINT), 0 };
	Microsoft::WRL::ComPtr<ID3D11Texture2D> tex;
	HRESULT hr = device->CreateTexture2D(&texDesc, &initData, tex.GetAddressOf());
	if (FAILED(hr)) return false;

	hr = device->CreateShaderResourceView(tex.Get(), nullptr, m_pWhiteTextureSRV.GetAddressOf());
	return SUCCEEDED(hr);
}

bool Model::SetupCommonResources(ID3D11Device* device)
{
	D3D11_BUFFER_DESC cbd = { sizeof(ConstantBuffer), D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER, 0, 0, 0 };
	if (FAILED(device->CreateBuffer(&cbd, nullptr, &m_pConstantBuffer))) return false;

	D3D11_SAMPLER_DESC sampDesc = {};
	sampDesc.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
	sampDesc.AddressU = sampDesc.AddressV = sampDesc.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
	if (FAILED(device->CreateSamplerState(&sampDesc, &m_pSamplerState))) return false;

	return SUCCEEDED(LoadShader(device));
}

// テクスチャ読み込みヘルパー
Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> Model::LoadSRV(ID3D11Device* device, const std::string& path) 
{
	Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> srv;
	std::wstring wpath = std::wstring(path.begin(), path.end());
	HRESULT hr = DirectX::CreateWICTextureFromFile(device, wpath.c_str(), nullptr, srv.GetAddressOf());
	return SUCCEEDED(hr) ? srv : nullptr;
}

bool Model::Init(ID3D11Device* device, const std::string& filepath)
{
	if (!CreateWhiteTexture(device)) return false;

	if (filepath.ends_with(".mymesh"))
	{
		if (!LoadMyMesh(device, filepath)) return false;
	}
	else
	{
		return false;
	}

	D3D11_BUFFER_DESC cbd = {};
	cbd.Usage = D3D11_USAGE_DEFAULT;
	cbd.ByteWidth = sizeof(ConstantBuffer);
	cbd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
	if (FAILED(device->CreateBuffer(&cbd, nullptr, &m_pConstantBuffer))) return false;

	// サンプラー作成
	D3D11_SAMPLER_DESC sampDesc = {};
	sampDesc.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
	sampDesc.AddressU = D3D11_TEXTURE_ADDRESS_WRAP;
	sampDesc.AddressV = D3D11_TEXTURE_ADDRESS_WRAP;
	sampDesc.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
	device->CreateSamplerState(&sampDesc, &m_pSamplerState);

	if (FAILED(LoadShader(device))) return false;

	return true;
}

bool Model::CreatePlane(ID3D11Device* device, const std::string& texturePath) 
{
	// 共有リソースの初期化
	if (!SetupCommonResources(device)) return false;
	CreateWhiteTexture(device);

	// 頂点データ 
	std::vector<MyEngine::Vertex> vertices = {
		//   座標(x,y,z)             法線(x,y,z)      UV(u,v)
		{ {-1.0f, 0.0f,  1.0f}, {0, 1, 0}, {0.0f, 0.0f} }, // 左上
		{ { 1.0f, 0.0f,  1.0f}, {0, 1, 0}, {1.0f, 0.0f} }, // 右上
		{ {-1.0f, 0.0f, -1.0f}, {0, 1, 0}, {0.0f, 1.0f} }, // 左下
		{ { 1.0f, 0.0f, -1.0f}, {0, 1, 0}, {1.0f, 1.0f} }, // 右下
	};

	// インデックスデータ
	std::vector<unsigned int> indices = { 0, 1, 2, 2, 1, 3 };

	Mesh mesh;
	mesh.indexCount = (UINT)indices.size();

	// バッファ作成
	D3D11_BUFFER_DESC vbd = { (UINT)(sizeof(MyEngine::Vertex) * vertices.size()), D3D11_USAGE_DEFAULT, D3D11_BIND_VERTEX_BUFFER, 0, 0, 0 };
	D3D11_SUBRESOURCE_DATA vd = { vertices.data(), 0, 0 };
	device->CreateBuffer(&vbd, &vd, mesh.vertexBuffer.GetAddressOf());

	D3D11_BUFFER_DESC ibd = { (UINT)(sizeof(unsigned int) * indices.size()), D3D11_USAGE_DEFAULT, D3D11_BIND_INDEX_BUFFER, 0, 0, 0 };
	D3D11_SUBRESOURCE_DATA id = { indices.data(), 0, 0 };
	device->CreateBuffer(&ibd, &id, mesh.indexBuffer.GetAddressOf());

	// テクスチャの設定
	if (!texturePath.empty())
	{
		mesh.textureSRV = LoadSRV(device, texturePath);
	}

	// 読み込み失敗、またはパス指定なしなら白テクスチャ
	if (!mesh.textureSRV)
	{
		mesh.textureSRV = m_pWhiteTextureSRV;
	}

	m_meshes.push_back(mesh);
	return true;
}

void Model::Draw(ID3D11DeviceContext* context, DirectX::XMMATRIX world, DirectX::XMMATRIX view, DirectX::XMMATRIX proj, DirectX::XMFLOAT2 uvScale)
{
	if (!m_pConstantBuffer || m_meshes.empty()) return;
	ConstantBuffer cb;
	cb.World = DirectX::XMMatrixTranspose(world);
	cb.View = DirectX::XMMatrixTranspose(view);
	cb.Projection = DirectX::XMMatrixTranspose(proj);
	cb.UVScale = { uvScale.x, uvScale.y, 1.0f, 1.0f };

	context->UpdateSubresource(m_pConstantBuffer.Get(), 0, nullptr, &cb, 0, 0);
	context->IASetInputLayout(m_pInputLayout.Get());
	context->VSSetShader(m_pVertexShader.Get(), nullptr, 0);
	context->PSSetShader(m_pPixelShader.Get(), nullptr, 0);

	ID3D11Buffer* pCB = m_pConstantBuffer.Get();
	context->VSSetConstantBuffers(0, 1, &pCB);

	ID3D11SamplerState* pSS = m_pSamplerState.Get();
	context->PSSetSamplers(0, 1, &pSS);

	for (auto& mesh : m_meshes) 
	{
		UINT stride = sizeof(MyEngine::Vertex), offset = 0;
		ID3D11Buffer* pVB = mesh.vertexBuffer.Get();
		context->IASetVertexBuffers(0, 1, &pVB, &stride, &offset);
		context->IASetIndexBuffer(mesh.indexBuffer.Get(), DXGI_FORMAT_R32_UINT, 0);
		context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

		ID3D11ShaderResourceView* pSRV = mesh.textureSRV.Get();
		context->PSSetShaderResources(0, 1, &pSRV);

		context->DrawIndexed(mesh.indexCount, mesh.startIndex, 0);
	}
}

void Model::UpdateConstantBuffer(ID3D11DeviceContext* context, DirectX::XMMATRIX world, DirectX::XMMATRIX view, DirectX::XMMATRIX proj)
{
	ConstantBuffer cb;
	cb.World = DirectX::XMMatrixTranspose(world);
	cb.View = DirectX::XMMatrixTranspose(view);
	cb.Projection = DirectX::XMMatrixTranspose(proj);
	cb.UVScale = { 1.0f, 1.0f, 1.0f, 1.0f };

	context->UpdateSubresource(m_pConstantBuffer.Get(), 0, nullptr, &cb, 0, 0);

	ID3D11Buffer* pCB = m_pConstantBuffer.Get();
	context->VSSetConstantBuffers(0, 1, &pCB);
}

HRESULT Model::LoadShader(ID3D11Device* device)
{
	HRESULT hr;
	Microsoft::WRL::ComPtr<ID3DBlob> pVSBlob;
	Microsoft::WRL::ComPtr<ID3DBlob> pPSBlob;

	// 頂点シェーダーの読み込み
	hr = D3DReadFileToBlob(L"Asset/Shader/VertexShader.cso", pVSBlob.GetAddressOf());
	if (FAILED(hr))
	{
		OutputDebugStringA("Failed to load VertexShader.cso\n");
		return hr;
	}

	hr = device->CreateVertexShader(pVSBlob->GetBufferPointer(), pVSBlob->GetBufferSize(), nullptr, m_pVertexShader.GetAddressOf());
	if (FAILED(hr)) return hr;

	// 入力レイアウトの作成
	D3D11_INPUT_ELEMENT_DESC layout[] =
	{
		{ "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 },
		{ "NORMAL",   0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0 },
		{ "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT,    0, 24, D3D11_INPUT_PER_VERTEX_DATA, 0 },
	};
	hr = device->CreateInputLayout(layout, ARRAYSIZE(layout), pVSBlob->GetBufferPointer(), pVSBlob->GetBufferSize(), m_pInputLayout.GetAddressOf());
	if (FAILED(hr)) return hr;

	// ピクセルシェーダーの読み込み
	hr = D3DReadFileToBlob(L"Asset/Shader/PixelShader.cso", pPSBlob.GetAddressOf());
	if (FAILED(hr))
	{
		OutputDebugStringA("Failed to load PixelShader.cso\n");
		return hr;
	}

	hr = device->CreatePixelShader(pPSBlob->GetBufferPointer(), pPSBlob->GetBufferSize(), nullptr, m_pPixelShader.GetAddressOf());
	return hr;
}

bool Model::CreateFromDynamicMesh(ID3D11Device* device, const std::vector<RoadVertex>& vertices, const std::vector<UINT>& indices, const std::string& texturePath)
{
	ClearMeshes(); // エディタで道を更新するたびに前回のメッシュを消す

	if (vertices.empty() || indices.empty()) return false;
	if (!SetupCommonResources(device)) return false;
	CreateWhiteTexture(device);

	// RoadVertex (道の頂点) を MyEngine::Vertex (描画用頂点) に変換
	std::vector<MyEngine::Vertex> myVertices(vertices.size());
	for (size_t i = 0; i < vertices.size(); ++i)
	{
		myVertices[i].pos = vertices[i].pos;
		myVertices[i].normal = vertices[i].normal;
		myVertices[i].uv = vertices[i].uv;
	}

	Mesh mesh;
	mesh.indexCount = (UINT)indices.size();

	// 頂点バッファの作成
	D3D11_BUFFER_DESC vbd = { (UINT)(sizeof(MyEngine::Vertex) * myVertices.size()), D3D11_USAGE_DEFAULT, D3D11_BIND_VERTEX_BUFFER, 0, 0, 0 };
	D3D11_SUBRESOURCE_DATA vd = { myVertices.data(), 0, 0 };
	device->CreateBuffer(&vbd, &vd, mesh.vertexBuffer.GetAddressOf());

	// インデックスバッファの作成
	D3D11_BUFFER_DESC ibd = { (UINT)(sizeof(UINT) * indices.size()), D3D11_USAGE_DEFAULT, D3D11_BIND_INDEX_BUFFER, 0, 0, 0 };
	D3D11_SUBRESOURCE_DATA id = { indices.data(), 0, 0 };
	device->CreateBuffer(&ibd, &id, mesh.indexBuffer.GetAddressOf());

	// テクスチャの設定
	if (!texturePath.empty())
	{
		mesh.textureSRV = LoadSRV(device, texturePath);
	}
	if (!mesh.textureSRV)
	{
		mesh.textureSRV = m_pWhiteTextureSRV;
	}

	m_meshes.push_back(mesh);
	return true;
}

void Model::ClearMeshes()
{
	m_meshes.clear();
}