#include "Sprite2D.h"
#include "SpriteManager.h"
#include <WICTextureLoader.h>
#include <iostream>

#pragma comment(lib, "dxguid.lib")

Sprite2D::Sprite2D()
{
    m_pos = { 0.0f, 0.0f };
    m_scale = { 1.0f, 1.0f };
    m_color = { 1.0f, 1.0f, 1.0f, 1.0f }; // 初期状態は不透明の白（そのままの色）
    m_origin = { 0.0f, 0.0f };            // 初期状態は左上が原点
}

Sprite2D::~Sprite2D()
{
    if (m_pSRV)
    {
        m_pSRV->Release();
        m_pSRV = nullptr;
    }
}

bool Sprite2D::Load(ID3D11Device* device, const std::string& filepath)
{
    // 文字列をwstringに変換
    std::wstring wpath(filepath.begin(), filepath.end());

    ID3D11Resource* resource = nullptr;
    HRESULT hr = DirectX::CreateWICTextureFromFile(device, wpath.c_str(), &resource, &m_pSRV);

    if (FAILED(hr))
    {
        std::cout << "[UI Error] Failed to load texture: " << filepath << std::endl;
        return false;
    }

    // 読み込んだテクスチャの「本来の幅と高さ（ピクセル数）」を取得して保存しておく
    ID3D11Texture2D* tex2D = nullptr;
    if (SUCCEEDED(resource->QueryInterface(IID_ID3D11Texture2D, (void**)&tex2D)))
    {
        D3D11_TEXTURE2D_DESC desc;
        tex2D->GetDesc(&desc);
        m_width = static_cast<float>(desc.Width);
        m_height = static_cast<float>(desc.Height);
        tex2D->Release();
    }
    resource->Release();

    return true;
}

void Sprite2D::Draw()
{
    if (!m_pSRV) return;

    // SpriteManagerから描画用のバッチをもらう
    auto batch = SpriteManager::Instance().GetSpriteBatch();
    if (batch)
    {
        // DirectXMathのベクター型に変換
        DirectX::XMVECTOR vPos = DirectX::XMLoadFloat2(&m_pos);
        DirectX::XMVECTOR vColor = DirectX::XMLoadFloat4(&m_color);
        DirectX::XMVECTOR vOrigin = DirectX::XMLoadFloat2(&m_origin);
        DirectX::XMVECTOR vScale = DirectX::XMLoadFloat2(&m_scale);

        // 切り取りフラグが立っていたら範囲のポインタを渡し、そうでないなら nullptr を渡す
        RECT* pSrcRect = m_useSrcRect ? &m_srcRect : nullptr;

        // 描画実行！
        batch->Draw(m_pSRV, vPos, pSrcRect, vColor, m_rotation, vOrigin, vScale);
    }
}