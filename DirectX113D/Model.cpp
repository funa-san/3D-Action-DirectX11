#include "Model.h"
#include <assimp/Importer.hpp>
#include <assimp/scene.h>
#include <assimp/postprocess.h>

#pragma comment(lib, "assimp-vc143-mtd.lib")

Model::~Model()
{
	if (m_pVertexBuffer) m_pVertexBuffer->Release();
	if (m_pIndexBuffer) m_pIndexBuffer->Release();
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

	return true;
}

void Model::Draw(ID3D11DeviceContext* context)
{
}
