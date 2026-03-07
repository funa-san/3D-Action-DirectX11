#include "Model.h"

#include <fstream>
#include <vector>
#include <iterator>
#include <d3dcompiler.h>
#include <assimp/Importer.hpp>
#include <assimp/scene.h>
#include <assimp/postprocess.h>

#pragma comment(lib, "d3dcompiler.lib")
#pragma comment(lib, "assimp-vc143-mtd.lib")

Model::~Model()
{
	SafeRelease(m_pVertexBuffer);
	SafeRelease(m_pIndexBuffer);
	SafeRelease(m_pConstantBuffer);
	SafeRelease(m_pVertexShader);
	SafeRelease(m_pPixelShader);
	SafeRelease(m_pInputLayout);
}

bool Model::LoadAssimp(const std::string filepath, std::vector<MyEngine::Vertex>& outvertices, std::vector<unsigned int>& outindices)
{
	Assimp::Importer importer;
	const aiScene* scene = importer.ReadFile(filepath, aiProcess_Triangulate | aiProcess_FlipUVs);

	if (!scene || scene->mFlags & AI_SCENE_FLAGS_INCOMPLETE || !scene->mRootNode) {
		return false;
	}

	aiMesh* mesh = scene->mMeshes[0]; // まずは1つ目のメッシュを対象にする

	for (unsigned int i = 0; i < mesh->mNumVertices; i++) {
		MyEngine::Vertex v;
		v.pos = { mesh->mVertices[i].x, mesh->mVertices[i].y, mesh->mVertices[i].z };
		if (mesh->HasNormals()) {
			v.normal = { mesh->mNormals[i].x, mesh->mNormals[i].y, mesh->mNormals[i].z };
		}
		if (mesh->mTextureCoords[0]) {
			v.uv = { mesh->mTextureCoords[0][i].x, mesh->mTextureCoords[0][i].y };
		}
		outvertices.push_back(v);
	}

	for (unsigned int i = 0; i < mesh->mNumFaces; i++) {
		aiFace face = mesh->mFaces[i];
		for (unsigned int j = 0; j < face.mNumIndices; j++) {
			outindices.push_back(face.mIndices[j]);
		}
	}
	return true;
}

bool Model::Init(ID3D11Device* device, const std::string& filepath)
{
	HRESULT hr;
	std::vector<MyEngine::Vertex> vertices;
	std::vector<unsigned int>     indices;

	// Assimpでファイルをロード
	if (!LoadAssimp(filepath, vertices, indices))
	{
		return false;
	}

	// 頂点バッファの作成
	D3D11_BUFFER_DESC vbd = {};
	vbd.Usage = D3D11_USAGE_DEFAULT;
	vbd.ByteWidth = sizeof(MyEngine::Vertex) * (UINT)vertices.size();
	vbd.BindFlags = D3D11_BIND_VERTEX_BUFFER;

	D3D11_SUBRESOURCE_DATA vinitdata = {};
	vinitdata.pSysMem = vertices.data();
	device->CreateBuffer(&vbd, &vinitdata, &m_pVertexBuffer);

	// インデックスバッファの作成
	m_indexcount = (UINT)indices.size();
	D3D11_BUFFER_DESC ibd = {};
	ibd.Usage = D3D11_USAGE_DEFAULT;
	ibd.ByteWidth = sizeof(unsigned int) * m_indexcount;
	ibd.BindFlags = D3D11_BIND_INDEX_BUFFER;

	D3D11_SUBRESOURCE_DATA iinitdata = {};
	iinitdata.pSysMem = indices.data();
	device->CreateBuffer(&ibd, &iinitdata, &m_pIndexBuffer);

	// 定数バッファの作成
	D3D11_BUFFER_DESC cbd = {};
	cbd.Usage = D3D11_USAGE_DEFAULT;
	cbd.ByteWidth = sizeof(DirectX::XMMATRIX) * 3;
	cbd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;

	hr = device->CreateBuffer(&cbd, nullptr, &m_pConstantBuffer);
	if (FAILED(hr)) return false;

	// シェーダーの読み込み 
	hr = LoadShader(device);
	if (FAILED(hr)) return false;

	// 頂点バッファの作成
	hr = device->CreateBuffer(&vbd, &vinitdata, &m_pVertexBuffer);
	if (FAILED(hr)) return false; // ★追加

	// インデックスバッファの作成
	hr = device->CreateBuffer(&ibd, &iinitdata, &m_pIndexBuffer);
	if (FAILED(hr)) return false; // ★追加


	return true;
}

void Model::Draw(ID3D11DeviceContext* context)
{
	// シェーダーをセット
	context->IASetInputLayout(m_pInputLayout);
	context->VSSetShader(m_pVertexShader, nullptr, 0);
	context->PSSetShader(m_pPixelShader, nullptr, 0);

	// 定数バッファをセット
	context->VSSetConstantBuffers(0, 1, &m_pConstantBuffer);

	// 頂点バッファをセット
	UINT stride = sizeof(MyEngine::Vertex); // 1頂点あたりのサイズ
	UINT offset = 0;	context->IASetVertexBuffers(0, 1, &m_pVertexBuffer, &stride, &offset);

	// インデックスバッファをセット
	context->IASetIndexBuffer(m_pIndexBuffer, DXGI_FORMAT_R32_UINT, 0);

	// プリミティブ形状をセット
	context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

	context->RSSetState(nullptr);
	context->OMSetDepthStencilState(nullptr, 0);

	// 描画命令
	context->DrawIndexed(m_indexcount, 0, 0);
}

void Model::UpdateConstantBuffer(ID3D11DeviceContext* context, DirectX::XMMATRIX world, DirectX::XMMATRIX view, DirectX::XMMATRIX proj)
{
	struct CB
	{
		DirectX::XMMATRIX world;
		DirectX::XMMATRIX view;
		DirectX::XMMATRIX proj;
	};

	CB cb;
	cb.world = DirectX::XMMatrixTranspose(world);
	cb.view = DirectX::XMMatrixTranspose(view);
	cb.proj = DirectX::XMMatrixTranspose(proj);

	// バッファを更新
	context->UpdateSubresource(m_pConstantBuffer, 0, nullptr, &cb, 0, 0);

	context->VSSetConstantBuffers(0, 1, &m_pConstantBuffer);
}

HRESULT Model::LoadShader(ID3D11Device* device)
{
	HRESULT hr;
	ID3DBlob* pVSBlob = nullptr;
	ID3DBlob* pErrorBlob = nullptr; // エラー詳細取得用

	// 頂点シェーダーのコンパイルと読み込み
	// ファイル名を "Shader/VertexShader.hlsl" に変更
	hr = D3DCompileFromFile(
		L"Shader/VertexShader.hlsl", // HLSLファイルを指定
		nullptr, nullptr,
		"main", "vs_5_0",            // エントリポイントとターゲット
		0, 0, &pVSBlob, &pErrorBlob
	);

	if (FAILED(hr)) {
		if (pErrorBlob) {
			OutputDebugStringA((char*)pErrorBlob->GetBufferPointer());
			pErrorBlob->Release();
		}
		return hr;
	}

	hr = device->CreateVertexShader(pVSBlob->GetBufferPointer(), pVSBlob->GetBufferSize(), nullptr, &m_pVertexShader);
	if (FAILED(hr)) return hr;

	// 入力レイアウトの作成 (変更なし)
	D3D11_INPUT_ELEMENT_DESC layout[] = {
		{ "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 },
		{ "NORMAL",   0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0 },
		{ "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT,    0, 24, D3D11_INPUT_PER_VERTEX_DATA, 0 },
	};
	hr = device->CreateInputLayout(layout, ARRAYSIZE(layout), pVSBlob->GetBufferPointer(), pVSBlob->GetBufferSize(), &m_pInputLayout);
	pVSBlob->Release();
	if (FAILED(hr)) return hr;

	// ピクセルシェーダーのコンパイルと読み込み
	ID3DBlob* pPSBlob = nullptr;
	hr = D3DCompileFromFile(
		L"Shader/PixelShader.hlsl", // HLSLファイルを指定
		nullptr, nullptr,
		"main", "ps_5_0",
		0, 0, &pPSBlob, &pErrorBlob
	);

	if (FAILED(hr)) return hr;
	hr = device->CreatePixelShader(pPSBlob->GetBufferPointer(), pPSBlob->GetBufferSize(), nullptr, &m_pPixelShader);
	pPSBlob->Release();

	return hr;
}