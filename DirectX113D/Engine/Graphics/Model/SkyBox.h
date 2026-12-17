#pragma once
#include <d3d11.h>
#include <wrl/client.h>
#include <DirectXMath.h>
#include <string>

/**
 * @class SkyBox
 * @brief パノラマ画像（正距円筒図法）を、画面いっぱいの三角形1枚で一番奥に貼って空を描く
 * @details 画素ごとに視線の向きを求め、その向きの経度・緯度でパノラマ画像を引く。
 *          画像の回転・明るさ・時間帯は LightingManager の設定から読む。
 */
class SkyBox
{
private:
    Microsoft::WRL::ComPtr<ID3D11VertexShader> m_pVertexShader;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> m_pPixelShader;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_pConstantBuffer;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_pSkySRV; ///< 空のパノラマ画像
    Microsoft::WRL::ComPtr<ID3D11SamplerState> m_pSkySampler;   ///< 横は繰り返し、縦は端で止める

    Microsoft::WRL::ComPtr<ID3D11RasterizerState> m_pRasterizerState;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilState> m_pDepthStencilState;

    std::string m_loadedTexturePath; ///< 読み込み済みの画像のパス（設定で別の画像に変わったら読み直す）

    /**
     * @brief パノラマ画像を読み込む
     * @return 読めたら true（失敗した時は空が描かれないだけで、ゲームは続けられる）
     */
    bool LoadSkyTexture(ID3D11Device* device, const std::string& path);

public:
    SkyBox() = default;
    ~SkyBox() = default;

    /// @brief シェーダー・描画設定・パノラマ画像を用意する
    void Init(ID3D11Device* device);

    /// @brief 空を描く（カメラの位置に関係なく、一番奥に描く）
    void Draw(ID3D11DeviceContext* context, const DirectX::XMMATRIX& view, const DirectX::XMMATRIX& proj);
};
