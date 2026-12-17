/**
 * @file GlowRenderer.h
 * @brief 光の板を集めて、まとめて加算で描くシングルトン
 * @details
 * 車を描く時に光の板を Add し、不透明な物体を全部描いた後に Draw する（Draw すると空になる）。
 * シェーダーはパーティクルと同じもの（位置・UV・色）を使う。何の光かは知らない。
 */
#pragma once
#include "Engine/Graphics/Effect/GlowQuad.h"

#include <d3d11.h>
#include <DirectXMath.h>
#include <wrl/client.h>
#include <vector>

class GlowRenderer
{
public:
    static constexpr size_t MAX_QUADS = 128; ///< 1フレームに描ける板の数（超えた分は描かない）

    static GlowRenderer& Instance()
    {
        static GlowRenderer instance;
        return instance;
    }

    bool Init(ID3D11Device* device);

    /// @brief このフレームに描く板を1枚足す
    void Add(const GlowQuad& quad);

    /// @brief 集めた板を描いて、空にする（不透明な物体の後に呼ぶ）
    void Draw(ID3D11DeviceContext* context, const DirectX::XMMATRIX& view, const DirectX::XMMATRIX& proj);

private:
    /// @brief 頂点（パーティクルのシェーダーと同じ並び）
    struct GlowVertex
    {
        DirectX::XMFLOAT3 pos;
        DirectX::XMFLOAT2 uv;
        DirectX::XMFLOAT4 color;
    };

    std::vector<GlowQuad> m_quads; ///< このフレームに描く板

    Microsoft::WRL::ComPtr<ID3D11Buffer> m_pVertexBuffer;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_pConstantBuffer;
    Microsoft::WRL::ComPtr<ID3D11VertexShader> m_pVertexShader;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> m_pPixelShader;
    Microsoft::WRL::ComPtr<ID3D11InputLayout> m_pInputLayout;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_pTextureSRV;
    Microsoft::WRL::ComPtr<ID3D11SamplerState> m_pSampler;
    Microsoft::WRL::ComPtr<ID3D11BlendState> m_pBlendState;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilState> m_pDepthState;
    Microsoft::WRL::ComPtr<ID3D11RasterizerState> m_pRasterizerState;

    GlowRenderer() { m_quads.reserve(MAX_QUADS); }
    ~GlowRenderer() = default;
    GlowRenderer(const GlowRenderer&) = delete;
    GlowRenderer& operator=(const GlowRenderer&) = delete;

    /// @brief 丸い光のテクスチャを作る（真ん中が濃く、縁が透明）
    bool CreateGlowTexture(ID3D11Device* device);
};
