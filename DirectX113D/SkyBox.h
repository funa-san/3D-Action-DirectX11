#pragma once
#include <d3d11.h>
#include <wrl/client.h>
#include <DirectXMath.h>
#include <string>

class SkyBox
{
private:
    Microsoft::WRL::ComPtr<ID3D11VertexShader> m_pVertexShader;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> m_pPixelShader;
    Microsoft::WRL::ComPtr<ID3D11InputLayout> m_pInputLayout;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_pVertexBuffer;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_pIndexBuffer;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_pConstantBuffer;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_pTextureRV; // テクスチャ用
    Microsoft::WRL::ComPtr<ID3D11SamplerState> m_pSampler;         // サンプラー用

    Microsoft::WRL::ComPtr<ID3D11RasterizerState> m_pRasterizerState;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilState> m_pDepthStencilState;

    float m_time = 0.0f; // 0.0: 昼 ～ 1.0: 夜
    DirectX::XMFLOAT3 m_sunDir = { 1.0f, 1.0f, -1.0f };
    DirectX::XMFLOAT2 m_screenSize = { 1280.0f, 720.0f };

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