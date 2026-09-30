#pragma once
#include <d3d11.h>
#include <wrl/client.h>
#include <DirectXMath.h>
#include <chrono>

/**
 * @class SkyBox
 * @brief カメラを囲むキューブに、大気散乱の式と生成した雲で空を描く
 * @details 太陽の向き・時間帯・空と雲の設定は LightingManager から読む（3Dモデルの光と必ずそろう）
 */
class SkyBox
{
private:
    Microsoft::WRL::ComPtr<ID3D11VertexShader> m_pVertexShader;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> m_pPixelShader;
    Microsoft::WRL::ComPtr<ID3D11InputLayout> m_pInputLayout;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_pVertexBuffer;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_pIndexBuffer;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_pConstantBuffer;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_pNoiseSRV; ///< 雲のノイズ用の乱数テクスチャ
    Microsoft::WRL::ComPtr<ID3D11SamplerState> m_pNoiseSampler;   ///< 乱数テクスチャ用（繰り返し・線形補間）

    Microsoft::WRL::ComPtr<ID3D11RasterizerState> m_pRasterizerState;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilState> m_pDepthStencilState;

    std::chrono::steady_clock::time_point m_startTime; ///< 雲を風で流すための経過時間の起点

    /**
     * @brief 雲のノイズ用の乱数テクスチャとサンプラーを作る
     * @return 作れたら true（失敗しても空は描ける。雲が出ないだけ）
     */
    bool CreateCloudNoise(ID3D11Device* device);

public:
    SkyBox() = default;
    ~SkyBox() = default;

    /// @brief キューブ・シェーダー・描画設定・雲のノイズを作る
    void Init(ID3D11Device* device);

    /// @brief 空を描く（カメラの位置に関係なく、一番奥に描く）
    void Draw(ID3D11DeviceContext* context, const DirectX::XMMATRIX& view, const DirectX::XMMATRIX& proj);
};