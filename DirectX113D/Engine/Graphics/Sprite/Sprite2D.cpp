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

void Sprite2D::SetUVRect(float u, float v, float uw, float vh)
{
    m_srcRect.left = static_cast<long>(u * m_width);
    m_srcRect.top = static_cast<long>(v * m_height);
    m_srcRect.right = static_cast<long>((u + uw) * m_width);
    m_srcRect.bottom = static_cast<long>((v + vh) * m_height);
    m_useSrcRect = true;
}

void Sprite2D::SetSourceRect(long x, long y, long width, long height)
{
    m_srcRect.left = x;
    m_srcRect.top = y;
    m_srcRect.right = x + width;
    m_srcRect.bottom = y + height;
    m_useSrcRect = true;
}

void Sprite2D::ClearSourceRect()
{
    m_useSrcRect = false;
}

void Sprite2D::SetUV(float uLeft, float vTop, float uRight, float vBottom)
{
    m_srcRect.left = static_cast<long>(uLeft * m_width);
    m_srcRect.top = static_cast<long>(vTop * m_height);
    m_srcRect.right = static_cast<long>(uRight * m_width);
    m_srcRect.bottom = static_cast<long>(vBottom * m_height);
    m_useSrcRect = true;
}

void Sprite2D::SetVerticalFrame(int currentFrame, int maxFrames)
{
    if (maxFrames <= 0) return;

    // 1始まりの番号を 0始まりの配列インデックスに変換し、安全な範囲に収める
    int index = currentFrame - 1;
    if (index < 0) index = 0;
    if (index >= maxFrames) index = maxFrames - 1;

    // 1段分の高さを計算
    float heightPerFrame = 1.0f / static_cast<float>(maxFrames);

    float vTop = index * heightPerFrame;
    float vBottom = vTop + heightPerFrame;

    // 先ほど作ったSetUVを呼ぶ
    SetUV(0.0f, vTop, 1.0f, vBottom);
}
