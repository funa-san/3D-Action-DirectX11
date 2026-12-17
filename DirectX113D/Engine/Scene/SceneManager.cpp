#include "Engine/Scene/SceneManager.h"
#include "Engine/Graphics/Sprite/SpriteManager.h"

SceneManager& SceneManager::Instance()
{
	static SceneManager instance;
	return instance;
}

void SceneManager::ChangeScene(std::unique_ptr<Scene> pNextScene, ID3D11Device* device)
{
    // 外の窓口は予約した時点で渡す（初期化されないまま破棄されるシーンも、デストラクタで窓口を使えるように）
    if (pNextScene)
    {
        pNextScene->SetServices(m_services);
    }

    // 即座に切り替えず、予約だけしておく
    // 既に予約が入っていた場合、古い方はここで自動的に破棄される
    m_pNextScene = std::move(pNextScene);
    m_pNextDevice = device;
}

bool SceneManager::Update(float dt)
{
    // 現在のシーンの更新処理を実行
    if (m_pCurrentScene)
    {
        m_pCurrentScene->Update(dt);
    }

    // Update処理が完全に終わった後でシーンを切り替える
    if (!m_pNextScene) return false;

    // 所有権を移すと同時に、古いシーンのデストラクタが走る
    m_pCurrentScene = std::move(m_pNextScene);

    // 新しいシーンを初期化する（外の窓口は ChangeScene で渡してある）
    m_pCurrentScene->Init(m_pNextDevice);

    // このフレームはこのあと新しいシーンで描くので、経過時間 0 で一度更新しておく。
    // 更新しないまま描くと、開発用パネルの幅（Update の中で決まる）が 0 のままでゲーム画面が一瞬広がったり、
    // UI の位置が決まる前の形が1フレームだけ映ったりして、切り替えの瞬間にちらつく
    m_pCurrentScene->Update(0.0f);

    // m_pNextScene は move によって空になっているので、デバイスだけクリアする
    m_pNextDevice = nullptr;
    return true;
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
    if (!m_pCurrentScene) return;

    // UI は 1280x720 の画面の座標の平行投影で描く。前後の Begin と End はここで呼ぶので、
    // シーンは DrawUI の中で Sprite2D::Draw を呼ぶだけでよい
    SpriteManager& sprites = SpriteManager::Instance();
    sprites.Begin();
    m_pCurrentScene->DrawUI(context);
    sprites.End();
}

void SceneManager::DrawSubWindows(ID3D11DeviceContext* context)
{
    if (m_pCurrentScene) m_pCurrentScene->DrawSubWindows(context);
}

float SceneManager::GetEditorPanelWidth() const
{
    return m_pCurrentScene ? m_pCurrentScene->GetEditorPanelWidth() : 0.0f;
}