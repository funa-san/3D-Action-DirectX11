#include "LobbyScene.h"
#include "Input.h"
#include "SceneManager.h"
#include "GameScene.h"
// #include "MultiplayerManager.h" // ネットワーク完成後に使います

void LobbyScene::Init(ID3D11Device* device)
{
    Input::Create();
    // 初期化時に渡されたデバイスを記憶しておく
    m_pDevice = device;

    // 将来的にはここで MultiplayerManager::Instance().Init(); を呼びます
}

void LobbyScene::Update()
{
    Input::Update();

    // 自分の準備が完了したら「Ready」を送信する
    // ※今回はテストのため、スペースキーを押したら直接GameSceneへ遷移させます
    if (Input::GetKeyPress(VK_SPACE) && !m_isReady)
    {
        m_isReady = true;

        // 記憶しておいた m_pDevice を渡して遷移！
        SceneManager::Instance().ChangeScene(new GameScene(), m_pDevice);
    }
}

void LobbyScene::Draw(ID3D11DeviceContext* context)
{
    // 「マッチング中...」「待機中 1/2」などのUIを描画する
}