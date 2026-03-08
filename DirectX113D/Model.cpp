#include "Model.h"

#include <fstream>
#include <vector>
#include <iterator>
#include <d3dcompiler.h>
#include <assimp/Importer.hpp>
#include <assimp/scene.h>
#include <assimp/postprocess.h>
#include <WICTextureLoader.h>

#pragma comment(lib, "d3dcompiler.lib")
#pragma comment(lib, "assimp-vc143-mtd.lib")

Model::~Model()
{
	for (auto& mesh : m_meshes) 
	{ 
		mesh.Release();
	}
	SafeRelease(m_pConstantBuffer);
	SafeRelease(m_pVertexShader);
	SafeRelease(m_pPixelShader);
	SafeRelease(m_pInputLayout);
	SafeRelease(m_pSamplerState);
}

bool Model::LoadAssimp(ID3D11Device* device, const std::string& filepath)
{
	Assimp::Importer importer;
	const aiScene* scene = importer.ReadFile(filepath, aiProcess_Triangulate | aiProcess_FlipUVs);
	if (!scene || !scene->mRootNode) return false;

	// メッシュの数だけループ
	for (unsigned int m = 0; m < scene->mNumMeshes; m++)
	{
		aiMesh* aiMeshPtr = scene->mMeshes[m];
		Mesh mesh;

		std::vector<MyEngine::Vertex> vertices;
		for (unsigned int i = 0; i < aiMeshPtr->mNumVertices; i++)
		{
			MyEngine::Vertex v;
			v.pos = { aiMeshPtr->mVertices[i].x, aiMeshPtr->mVertices[i].y, aiMeshPtr->mVertices[i].z };
			v.normal = aiMeshPtr->HasNormals() ? DirectX::XMFLOAT3(aiMeshPtr->mNormals[i].x, aiMeshPtr->mNormals[i].y, aiMeshPtr->mNormals[i].z) : DirectX::XMFLOAT3(0, 0, 0);
			v.uv = aiMeshPtr->mTextureCoords[0] ? DirectX::XMFLOAT2(aiMeshPtr->mTextureCoords[0][i].x, aiMeshPtr->mTextureCoords[0][i].y) : DirectX::XMFLOAT2(0, 0);
			vertices.push_back(v);
		}

		std::vector<unsigned int> indices;
		for (unsigned int i = 0; i < aiMeshPtr->mNumFaces; i++)
		{
			for (unsigned int j = 0; j < aiMeshPtr->mFaces[i].mNumIndices; j++)
			{
				indices.push_back(aiMeshPtr->mFaces[i].mIndices[j]);
			}
		}
		mesh.indexCount = (UINT)indices.size();

		// バッファ作成
		D3D11_BUFFER_DESC vbd = { (UINT)(sizeof(MyEngine::Vertex) * vertices.size()), D3D11_USAGE_DEFAULT, D3D11_BIND_VERTEX_BUFFER, 0, 0, 0 };
		D3D11_SUBRESOURCE_DATA vd = { vertices.data(), 0, 0 };
		device->CreateBuffer(&vbd, &vd, &mesh.vertexBuffer);

		D3D11_BUFFER_DESC ibd = { (UINT)(sizeof(unsigned int) * indices.size()), D3D11_USAGE_DEFAULT, D3D11_BIND_INDEX_BUFFER, 0, 0, 0 };
		D3D11_SUBRESOURCE_DATA id = { indices.data(), 0, 0 };
		device->CreateBuffer(&ibd, &id, &mesh.indexBuffer);

		if (scene->HasMaterials()) {
			aiMaterial* material = scene->mMaterials[aiMeshPtr->mMaterialIndex];
			aiString texPath;

			if (material->GetTexture(aiTextureType_DIFFUSE, 0, &texPath) == AI_SUCCESS) {
				const char* pathStr = texPath.C_Str();

				// 1. まずは「埋め込みテクスチャ」として存在するか確認
				const aiTexture* embeddedTexture = scene->GetEmbeddedTexture(pathStr);

				if (embeddedTexture) {
					// --- 埋め込まれている場合 (メモリからロード) ---
					if (embeddedTexture->mHeight == 0) {
						// 圧縮データ（png/jpg）がメモリに乗っている状態
						DirectX::CreateWICTextureFromMemory(
							device,
							reinterpret_cast<const uint8_t*>(embeddedTexture->pcData),
							embeddedTexture->mWidth, // データサイズ
							nullptr,
							&mesh.textureSRV
						);
					}
				}
				else {
					// --- 埋め込まれていない場合 (ファイルからロード) ---
					std::string fileName = pathStr;
					// パスからファイル名だけを抽出
					size_t lastSlash = fileName.find_last_of("\\/");
					if (std::string::npos != lastSlash) {
						fileName = fileName.substr(lastSlash + 1);
					}

					std::string fullPath = "Asset/Model/" + fileName;
					std::wstring wPath(fullPath.begin(), fullPath.end());

					HRESULT hr = DirectX::CreateWICTextureFromFile(
						device,
						wPath.c_str(),
						nullptr,
						&mesh.textureSRV
					);

					if (FAILED(hr)) {
						OutputDebugStringA(("Texture Load Failed: " + fullPath + "\n").c_str());
					}
				}
			}
		}

		m_meshes.push_back(mesh);
	}
	return true;
}

bool Model::Init(ID3D11Device* device, const std::string& filepath)
{
	if (!LoadAssimp(device, filepath)) return false;

	D3D11_BUFFER_DESC cbd = {};
	cbd.Usage = D3D11_USAGE_DEFAULT;
	cbd.ByteWidth = sizeof(DirectX::XMMATRIX) * 3;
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

void Model::Draw(ID3D11DeviceContext* context)
{
	context->IASetInputLayout(m_pInputLayout);
	context->VSSetShader(m_pVertexShader, nullptr, 0);
	context->PSSetShader(m_pPixelShader, nullptr, 0);
	context->VSSetConstantBuffers(0, 1, &m_pConstantBuffer);
	context->PSSetSamplers(0, 1, &m_pSamplerState);

	// メッシュごとに描画
	for (auto& mesh : m_meshes)
	{
		UINT stride = sizeof(MyEngine::Vertex), offset = 0;
		context->IASetVertexBuffers(0, 1, &mesh.vertexBuffer, &stride, &offset);
		context->IASetIndexBuffer(mesh.indexBuffer, DXGI_FORMAT_R32_UINT, 0);
		context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

		if (mesh.textureSRV) context->PSSetShaderResources(0, 1, &mesh.textureSRV);

		context->DrawIndexed(mesh.indexCount, 0, 0);
	}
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

	if (FAILED(hr))
	{
		if (pErrorBlob)
		{
			OutputDebugStringA((char*)pErrorBlob->GetBufferPointer());
			pErrorBlob->Release();
		}
		return hr;
	}

	hr = device->CreateVertexShader(pVSBlob->GetBufferPointer(), pVSBlob->GetBufferSize(), nullptr, &m_pVertexShader);
	if (FAILED(hr)) return hr;

	// 入力レイアウトの作成 (変更なし)
	D3D11_INPUT_ELEMENT_DESC layout[] = 
	{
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