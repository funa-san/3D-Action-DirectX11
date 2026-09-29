#pragma once
#include <d3d11.h>
#include <wrl/client.h>
#include <DirectXMath.h>
#include <chrono>
#include <string>

/**
 * @class SkyBox
 * @brief カメラを囲むキューブに空を描く（大気散乱の式と生成した雲、または写真のパノラマ）
 * @details 太陽の向き・時間帯・空と雲の設定は LightingManager から読む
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
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_pTextureRV; // 写真の空のテクスチャ
    Microsoft::WRL::ComPtr<ID3D11SamplerState> m_pSampler;         // 写真の空用のサンプラー
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_pNoiseSRV;  // 雲のノイズ用の乱数テクスチャ
    Microsoft::WRL::ComPtr<ID3D11SamplerState> m_pNoiseSampler;    // 乱数テクスチャ用（繰り返し・線形補間）

    Microsoft::WRL::ComPtr<ID3D11RasterizerState> m_pRasterizerState;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilState> m_pDepthStencilState;

    float m_time = 0.0f;                               ///< 0.0: 昼 ～ 1.0: 夜（描画は LightingManager の値を使う）
    std::chrono::steady_clock::time_point m_startTime; ///< 雲を風で流すための経過時間の起点

    /**
     * @brief 雲のノイズ用の乱数テクスチャとサンプラーを作る
     * @return 作れたら true（失敗しても空は描ける。雲が出ないだけ）
     */
    bool CreateCloudNoise(ID3D11Device* device);

public:
    SkyBox();
    ~SkyBox() = default;

    void Init(ID3D11Device* device);
    void Update(float time);
    void Draw(ID3D11DeviceContext* context, const DirectX::XMMATRIX& view, const DirectX::XMMATRIX& proj);
    void LoadTexture(ID3D11Device* device, const std::wstring& fileName);

    void SetTime(float time) { m_time = time; }
    float GetTime() const { return m_time; }
};