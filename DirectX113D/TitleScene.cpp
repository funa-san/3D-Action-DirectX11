#include "TitleScene.h"
#include "Input.h"
#include "SceneManager.h"
#include "LobbyScene.h"

void TitleScene::Init(ID3D11Device* device)
{
    Input::Create();
    // 初期化時に渡されたデバイスを記憶しておく
    m_pDevice = device;
    // タイトルロゴの読み込みなど
}

void TitleScene::Update()
{
    Input::Update();

    // Enterキーが押されたらロビー（マッチング）画面へ遷移
    if (Input::GetKeyPress(VK_RETURN))
    {
        SceneManager::Instance().ChangeScene(new LobbyScene(), m_pDevice);
    }
}

void TitleScene::Draw(ID3D11DeviceContext* context)
{
    // タイトルの文字などを描画
}