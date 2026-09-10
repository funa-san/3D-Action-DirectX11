#include "SceneManager.h"

SceneManager& SceneManager::Instance()
{
	static SceneManager instance;
	return instance;
}

void SceneManager::ChangeScene(Scene* pNextScene, ID3D11Device* device)
{
	// 即座に切り替えず、予約だけしておく
	m_pNextScene = pNextScene;
	m_pNextDevice = device;
}

void SceneManager::Update()
{
    // 現在のシーンの更新処理を実行
    if (m_pCurrentScene)
    {
        m_pCurrentScene->Update();
    }

    // Update処理が完全に終わった後でシーンを切り替える
    if (m_pNextScene)
    {
        // 古いシーンを破棄し、新しいシーンをセット
        m_pCurrentScene.reset(m_pNextScene);

        // 新しいシーンを初期化
        if (m_pCurrentScene)
        {
            m_pCurrentScene->Init(m_pNextDevice);
        }

        // 予約をクリア
        m_pNextScene = nullptr;
        m_pNextDevice = nullptr;
    }
}

void SceneManager::Draw(ID3D11DeviceContext* context)
{
	if (m_pCurrentScene)
	{
		m_pCurrentScene->Draw(context);
	}
}

void SceneManager::DrawUI(ID3D11DeviceContext* context)
{
    if (m_pCurrentScene)
    {
        m_pCurrentScene->DrawUI(context);
    }
}