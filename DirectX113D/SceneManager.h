#pragma once
#include <memory>
#include "Scene.h"

class SceneManager
{
private:
	//現在のシーンのメモリを管理
	std::unique_ptr<Scene> m_pCurrentScene = nullptr;
	SceneManager() = default;

public:
	static SceneManager& Instance();

	// 新しいシーンに切り替える
	void ChangeScene(Scene* pNextScene, ID3D11Device* device);

	void Update();

	void Draw(ID3D11DeviceContext* context);
};

