#include "Engine/Graphics/Sprite/SpriteManager.h"

void SpriteManager::Init(ID3D11Device* device, ID3D11DeviceContext* context)
{
    // DirectX Tool Kit のスプライトバッチとコモンステートを生成
    m_spriteBatch = std::make_unique<DirectX::SpriteBatch>(context);
    m_states = std::make_unique<DirectX::CommonStates>(device);
}

void SpriteManager::Begin()
{
    if (!m_spriteBatch || m_isDrawing) return;

    // 内部解像度(1280x720)で指定されたUI座標を、実際の描画領域へ変換する行列
    const DirectX::XMMATRIX transform =
        DirectX::XMMatrixScaling(m_layout.scale, m_layout.scale, 1.0f) *
        DirectX::XMMatrixTranslation(m_layout.offsetX, m_layout.offsetY, 0.0f);

    // アルファブレンド（PNGの半透明や透明部分など）を綺麗に抜く設定で描画を開始する
    m_spriteBatch->Begin(DirectX::SpriteSortMode_Deferred, m_states->NonPremultiplied(),
        nullptr, nullptr, nullptr, nullptr, transform);
    m_isDrawing = true;
}

void SpriteManager::End()
{
    if (!m_isDrawing) return;

    // 描画命令をグラフィックボードに送信して完了する
    m_spriteBatch->End();
    m_isDrawing = false;
}

SpriteManager& SpriteManager::Instance()
{
    static SpriteManager instance;
    return instance;
}
