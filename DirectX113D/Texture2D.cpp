#include "Texture2D.h"

bool Texture2D::Load(ID3D11Device* device, const std::string& filepath)
{
    std::wstring wpath(filepath.begin(), filepath.end());
    ID3D11Resource* resource = nullptr;

    // 画像の読み込み
    HRESULT hr = DirectX::CreateWICTextureFromFile(device, wpath.c_str(), &resource, &m_pSRV);
    if (SUCCEEDED(hr) && resource)
    {
        // 画像本来のピクセルサイズを抽出して保存しておく
        ID3D11Texture2D* tex2D = nullptr;
        if (SUCCEEDED(resource->QueryInterface(__uuidof(ID3D11Texture2D), (void**)&tex2D)))
        {
            D3D11_TEXTURE2D_DESC desc;
            tex2D->GetDesc(&desc);
            m_width = desc.Width;
            m_height = desc.Height;
            tex2D->Release();
        }
        resource->Release();
        return true;
    }
    return false;
}