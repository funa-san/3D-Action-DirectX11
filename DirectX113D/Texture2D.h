#pragma once
#include <d3d11.h>
#include <string>
#include <WICTextureLoader.h>

/**
 * @brief 2D UIなどを描画するためのテクスチャ管理クラス
 */
class Texture2D
{
private:
    ID3D11ShaderResourceView* m_pSRV = nullptr;
    int m_width = 0;
    int m_height = 0;

public:
    Texture2D() = default;
    ~Texture2D() { if (m_pSRV) m_pSRV->Release(); }

    /**
     * @brief テクスチャ画像を読み込み、縦横のピクセルサイズを取得する
     * @param device D3D11デバイス
     * @param filepath 画像ファイルへのパス（例: "Asset/Texture/UI_Speed.png"）
     * @return 成功したらtrue
     */
    bool Load(ID3D11Device* device, const std::string& filepath);

    ID3D11ShaderResourceView* GetSRV() const { return m_pSRV; }
    int GetWidth() const { return m_width; }
    int GetHeight() const { return m_height; }
};