#include "Engine/Resource/TextureLibrary.h"
#include "Engine/Utility/StringUtility.h"

#include <WICTextureLoader.h>
#include <iostream>

TextureLibrary& TextureLibrary::Instance()
{
    static TextureLibrary instance;
    return instance;
}

Texture TextureLibrary::Load(ID3D11Device* device, const std::string& path)
{
    // 読み込み済みなら、それを渡す（ComPtr のコピーで参照カウントが1つ増えるだけ）
    if (auto it = m_textures.find(path); it != m_textures.end())
    {
        return it->second;
    }

    if (device == nullptr || path.empty()) return {};

    // ミップマップを作るには描く窓口（コンテキスト）も要る
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> context;
    device->GetImmediateContext(context.GetAddressOf());

    Microsoft::WRL::ComPtr<ID3D11Resource> resource;
    Texture texture;
    const HRESULT hr = DirectX::CreateWICTextureFromFile(
        device, context.Get(), StringUtility::ToWide(path).c_str(),
        resource.GetAddressOf(), texture.srv.GetAddressOf());
    if (FAILED(hr))
    {
        std::cout << "[Texture Error] Failed to load texture: " << path << std::endl;
        return {};
    }

    // 画像の本来の大きさを覚えておく（スプライトの切り取りや中心の計算に使う）
    Microsoft::WRL::ComPtr<ID3D11Texture2D> texture2D;
    if (SUCCEEDED(resource.As(&texture2D)))
    {
        D3D11_TEXTURE2D_DESC desc = {};
        texture2D->GetDesc(&desc);
        texture.width = desc.Width;
        texture.height = desc.Height;
    }

    m_textures.emplace(path, texture);
    return texture;
}
