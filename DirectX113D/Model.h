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
	UINT m_indexcount = 0;
public:
	Model() = default;
	~Model();

	// ƒ‚ƒfƒ‹‚Ì‰Šú‰»
	bool Init(ID3D11Device* device, const std::string& filepath);
	// •`‰æ
	void Draw(ID3D11DeviceContext* context);
};