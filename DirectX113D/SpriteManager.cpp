#include "SpriteManager.h"

void SpriteManager::Init(ID3D11Device* device, ID3D11DeviceContext* context)
{
    // DirectX Tool Kit のスプライトバッチとコモンステートを生成
    m_spriteBatch = std::make_unique<DirectX::SpriteBatch>(context);
    m_states = std::make_unique<DirectX::CommonStates>(device);
}

void SpriteManager::Begin()
{
    // アルファブレンド（PNGの半透明や透明部分など）を綺麗に抜く設定で描画を開始する
    m_spriteBatch->Begin(DirectX::SpriteSortMode_Deferred, m_states->NonPremultiplied());
}

void SpriteManager::End()
{
    // 描画命令をグラフィックボードに送信して完了する
    m_spriteBatch->End();
}