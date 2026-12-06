/**
 * @brief ポストプロセス用のオフスクリーン描画先を管理するクラス
 * @details
 * MSAA付きのレンダーターゲットへ描画し、ResolveSubresourceで
 * シェーダーから読める非MSAAテクスチャへ変換します。
 * MSAAテクスチャは直接サンプリングできないため、この解決処理が必須です。
 */
#pragma once
#include <d3d11.h>
#include <wrl/client.h>

class RenderTexture
{
private:
    UINT m_width = 0;
    UINT m_height = 0;
    DXGI_FORMAT m_format = DXGI_FORMAT_R16G16B16A16_FLOAT;

    // MSAA付きの描画先
    Microsoft::WRL::ComPtr<ID3D11Texture2D> m_pColorTexture;
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> m_pRTV;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> m_pDepthTexture;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilView> m_pDSV;

    // MSAAを解決した後の、シェーダーから読めるテクスチャ
    Microsoft::WRL::ComPtr<ID3D11Texture2D> m_pResolvedTexture;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_pSRV;

public:
    /**
     * @brief オフスクリーンの描画先一式を生成する
     * @param device D3D11 デバイス
     * @param width 幅（ピクセル）
     * @param height 高さ（ピクセル）
     * @param sampleCount MSAAのサンプル数（バックバッファと揃える）
     */
    bool Init(ID3D11Device* device, UINT width, UINT height, UINT sampleCount);

    /**
     * @brief 描画先をこのテクスチャに切り替え、内容をクリアする
     */
    void Begin(ID3D11DeviceContext* context, const float clearColor[4]);

    /**
     * @brief MSAAテクスチャを非MSAAへ解決し、サンプリング可能にする
     */
    void Resolve(ID3D11DeviceContext* context);

    /**
     * @brief 解決済みテクスチャのSRVを取得する（Resolve後に有効）
     */
    ID3D11ShaderResourceView* GetSRV() const { return m_pSRV.Get(); }
};