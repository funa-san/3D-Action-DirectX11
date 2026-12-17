#include "Engine/Graphics/Sprite/Sprite2D.h"
#include "Engine/Graphics/Sprite/SpriteManager.h"
#include "Engine/Resource/TextureLibrary.h"

Sprite2D::Sprite2D()
{
    m_pos = { 0.0f, 0.0f };
    m_scale = { 1.0f, 1.0f };
    m_color = { 1.0f, 1.0f, 1.0f, 1.0f }; // 初期状態は不透明の白（そのままの色）
    m_origin = { 0.0f, 0.0f };            // 初期状態は左上が原点
}

bool Sprite2D::Load(ID3D11Device* device, const std::string& filepath)
{
    // 同じ画像はアプリの中で1枚だけ（ほかのスプライトが読んでいれば、それを使う）
    const Texture texture = TextureLibrary::Instance().Load(device, filepath);
    if (!texture) return false; // 理由は TextureLibrary がログに出す

    m_pSRV = texture.srv;
    m_width = static_cast<float>(texture.width);
    m_height = static_cast<float>(texture.height);
    return true;
}

void Sprite2D::Draw()
{
    if (!m_pSRV) return;

    // UI を描く時間（シーンの DrawUI の中）でなければ描かない（バッチが始まっていないと SpriteBatch が例外を投げる）
    SpriteManager& sprites = SpriteManager::Instance();
    if (!sprites.IsDrawing()) return;

    // SpriteManagerから描画用のバッチをもらう
    auto batch = sprites.GetSpriteBatch();
    if (batch)
    {
        // DirectXMathのベクター型に変換
        DirectX::XMVECTOR vPos = DirectX::XMLoadFloat2(&m_pos);
        DirectX::XMVECTOR vColor = DirectX::XMLoadFloat4(&m_color);
        DirectX::XMVECTOR vOrigin = DirectX::XMLoadFloat2(&m_origin);
        DirectX::XMVECTOR vScale = DirectX::XMLoadFloat2(&m_scale);

        // 切り取りフラグが立っていたら範囲のポインタを渡し、そうでないなら nullptr を渡す
        RECT* pSrcRect = m_useSrcRect ? &m_srcRect : nullptr;

        // 描画
        batch->Draw(m_pSRV.Get(), vPos, pSrcRect, vColor, m_rotation, vOrigin, vScale);
    }
}