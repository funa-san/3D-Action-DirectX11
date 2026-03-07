#include "SceneManager.h"

SceneManager& SceneManager::Instance()
{
	static SceneManager instance;
	return instance;
}

void SceneManager::ChangeScene(Scene* pNextScene, ID3D11Device* device)
{
	// 新しいシーンをセット
	m_pCurrentScene.reset(pNextScene);

	//新しいシーンを初期化
	if (m_pCurrentScene)
	{
		m_pCurrentScene->Init(device);
	}
}

void SceneManager::Update()
{
	if (m_pCurrentScene)
	{
		m_pCurrentScene->Update();
	}
}

void SceneManager::Draw(ID3D11DeviceContext* context)
{
	if (m_pCurrentScene)
	{
		m_pCurrentScene->Draw(context);
	}
}
