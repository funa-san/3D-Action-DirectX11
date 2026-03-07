#pragma once
#include "Scene.h"
#include "Model.h"
#include "GameObject.h"
#include <DirectXMath.h>

class GameScene : public Scene
{
private:
	Model* m_pPlayerModel;
	std::vector<std::unique_ptr<GameObject>> m_gameObjects;

	// 行列
	DirectX::XMMATRIX m_world;
	DirectX::XMMATRIX m_view;
	DirectX::XMMATRIX m_proj;

public:
	void Init(ID3D11Device* device) override;
	void Update() override;
	void Draw(ID3D11DeviceContext* context) override;
};

