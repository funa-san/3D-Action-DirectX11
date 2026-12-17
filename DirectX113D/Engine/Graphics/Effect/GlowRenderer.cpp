#include "Engine/Graphics/Effect/GlowRenderer.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <d3dcompiler.h>

#pragma comment(lib, "d3dcompiler.lib")

using namespace DirectX;

namespace
{
    constexpr UINT GLOW_TEX_SIZE = 64; ///< 丸い光のテクスチャの大きさ
}

bool GlowRenderer::CreateGlowTexture(ID3D11Device* device)
{
    std::vector<uint32_t> pixels(GLOW_TEX_SIZE * GLOW_TEX_SIZE);
    for (UINT y = 0; y < GLOW_TEX_SIZE; ++y)
    {
        for (UINT x = 0; x < GLOW_TEX_SIZE; ++x)
        {
            const float dx = (x + 0.5f) / GLOW_TEX_SIZE * 2.0f - 1.0f;
            const float dy = (y + 0.5f) / GLOW_TEX_SIZE * 2.0f - 1.0f;
            const float fade = std::clamp(1.0f - std::hypot(dx, dy), 0.0f, 1.0f);
            pixels[y * GLOW_TEX_SIZE + x] = (static_cast<uint32_t>(fade * fade * 255.0f) << 24) | 0x00FFFFFF; // 0xAABBGGRR
        }
    }

    D3D11_TEXTURE2D_DESC desc = {};
    desc.Width = GLOW_TEX_SIZE;
    desc.Height = GLOW_TEX_SIZE;
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_IMMUTABLE;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;

    D3D11_SUBRESOURCE_DATA initData = {};
    initData.pSysMem = pixels.data();
    initData.SysMemPitch = GLOW_TEX_SIZE * sizeof(uint32_t);

    Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
    if (FAILED(device->CreateTexture2D(&desc, &initData, texture.GetAddressOf()))) return false;
    return SUCCEEDED(device->CreateShaderResourceView(texture.Get(), nullptr, m_pTextureSRV.GetAddressOf()));
}

bool GlowRenderer::Init(ID3D11Device* device)
{
    if (!device) return false;
    if (m_pVertexBuffer) return true; // 2回目は何もしない

    // --- シェーダー（パーティクルと同じもの） ---
    Microsoft::WRL::ComPtr<ID3DBlob> vsBlob;
    Microsoft::WRL::ComPtr<ID3DBlob> psBlob;
    if (FAILED(D3DReadFileToBlob(L"Asset/Shader/VS_Particle.cso", vsBlob.GetAddressOf())) ||
        FAILED(D3DReadFileToBlob(L"Asset/Shader/PS_Particle.cso", psBlob.GetAddressOf())))
    {
        std::cout << "[Glow Error] Failed to load the particle shaders" << std::endl;
        return false;
    }
    if (FAILED(device->CreateVertexShader(vsBlob->GetBufferPointer(), vsBlob->GetBufferSize(), nullptr, m_pVertexShader.GetAddressOf()))) return false;
    if (FAILED(device->CreatePixelShader(psBlob->GetBufferPointer(), psBlob->GetBufferSize(), nullptr, m_pPixelShader.GetAddressOf()))) return false;

    const D3D11_INPUT_ELEMENT_DESC layout[] =
    {
        { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT,    0,  0, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT,       0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "COLOR",    0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 20, D3D11_INPUT_PER_VERTEX_DATA, 0 },
    };
    if (FAILED(device->CreateInputLayout(layout, _countof(layout), vsBlob->GetBufferPointer(), vsBlob->GetBufferSize(), m_pInputLayout.GetAddressOf()))) return false;

    // --- 定数バッファ ---
    D3D11_BUFFER_DESC cbDesc = {};
    cbDesc.Usage = D3D11_USAGE_DEFAULT;
    cbDesc.ByteWidth = sizeof(XMMATRIX);
    cbDesc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    if (FAILED(device->CreateBuffer(&cbDesc, nullptr, m_pConstantBuffer.GetAddressOf()))) return false;

    // --- 加算の合成（光なので、元の色に足す） ---
    D3D11_BLEND_DESC blendDesc = {};
    auto& target = blendDesc.RenderTarget[0];
    target.BlendEnable = TRUE;
    target.SrcBlend = D3D11_BLEND_SRC_ALPHA;
    target.DestBlend = D3D11_BLEND_ONE;
    target.BlendOp = D3D11_BLEND_OP_ADD;
    target.SrcBlendAlpha = D3D11_BLEND_ZERO;
    target.DestBlendAlpha = D3D11_BLEND_ONE;
    target.BlendOpAlpha = D3D11_BLEND_OP_ADD;
    target.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    if (FAILED(device->CreateBlendState(&blendDesc, m_pBlendState.GetAddressOf()))) return false;

    // --- 深度：手前の物には隠れるが、後ろの物を消さないよう書き込まない ---
    D3D11_DEPTH_STENCIL_DESC dsDesc = {};
    dsDesc.DepthEnable = TRUE;
    dsDesc.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
    dsDesc.DepthFunc = D3D11_COMPARISON_LESS;
    if (FAILED(device->CreateDepthStencilState(&dsDesc, m_pDepthState.GetAddressOf()))) return false;

    // --- ラスタライザー：板の表裏を気にせず描く ---
    D3D11_RASTERIZER_DESC rsDesc = {};
    rsDesc.FillMode = D3D11_FILL_SOLID;
    rsDesc.CullMode = D3D11_CULL_NONE;
    rsDesc.DepthClipEnable = TRUE;
    if (FAILED(device->CreateRasterizerState(&rsDesc, m_pRasterizerState.GetAddressOf()))) return false;

    // --- サンプラー ---
    D3D11_SAMPLER_DESC sampDesc = {};
    sampDesc.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sampDesc.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
    sampDesc.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
    sampDesc.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    sampDesc.ComparisonFunc = D3D11_COMPARISON_NEVER;
    sampDesc.MaxLOD = D3D11_FLOAT32_MAX;
    if (FAILED(device->CreateSamplerState(&sampDesc, m_pSampler.GetAddressOf()))) return false;

    if (!CreateGlowTexture(device)) return false;

    // --- 頂点バッファ（毎フレーム書き換える）。最後に作り、これがあれば全部そろっている印にする ---
    D3D11_BUFFER_DESC vbDesc = {};
    vbDesc.Usage = D3D11_USAGE_DYNAMIC;
    vbDesc.ByteWidth = static_cast<UINT>(sizeof(GlowVertex) * MAX_QUADS * 6);
    vbDesc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    vbDesc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    return SUCCEEDED(device->CreateBuffer(&vbDesc, nullptr, m_pVertexBuffer.GetAddressOf()));
}

void GlowRenderer::Add(const GlowQuad& quad)
{
    if (m_quads.size() < MAX_QUADS) m_quads.push_back(quad);
}

void GlowRenderer::Draw(ID3D11DeviceContext* context, const XMMATRIX& view, const XMMATRIX& proj)
{
    if (m_quads.empty()) return;

    D3D11_MAPPED_SUBRESOURCE mapped;
    if (!context || !m_pVertexBuffer ||
        FAILED(context->Map(m_pVertexBuffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped)))
    {
        m_quads.clear();
        return;
    }

    // 板1枚を三角形2枚にする（四隅の右・上の符号）
    constexpr float CORNERS[6][2] = { { -1, 1 }, { 1, 1 }, { -1, -1 }, { -1, -1 }, { 1, 1 }, { 1, -1 } };

    GlowVertex* vertex = static_cast<GlowVertex*>(mapped.pData);
    for (const GlowQuad& q : m_quads)
    {
        for (const auto& [r, u] : CORNERS)
        {
            *vertex++ = {
                { q.center.x + q.right.x * r + q.up.x * u,
                  q.center.y + q.right.y * r + q.up.y * u,
                  q.center.z + q.right.z * r + q.up.z * u },
                { r * 0.5f + 0.5f, 0.5f - u * 0.5f },
                { q.color.x, q.color.y, q.color.z, 1.0f } };
        }
    }
    context->Unmap(m_pVertexBuffer.Get(), 0);

    const UINT vertexCount = static_cast<UINT>(m_quads.size() * 6);
    m_quads.clear();

    const XMMATRIX viewProj = XMMatrixTranspose(view * proj);
    context->UpdateSubresource(m_pConstantBuffer.Get(), 0, nullptr, &viewProj, 0, 0);

    const UINT stride = sizeof(GlowVertex);
    const UINT offset = 0;
    context->IASetInputLayout(m_pInputLayout.Get());
    context->IASetVertexBuffers(0, 1, m_pVertexBuffer.GetAddressOf(), &stride, &offset);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->VSSetShader(m_pVertexShader.Get(), nullptr, 0);
    context->PSSetShader(m_pPixelShader.Get(), nullptr, 0);
    context->VSSetConstantBuffers(0, 1, m_pConstantBuffer.GetAddressOf());
    context->PSSetShaderResources(0, 1, m_pTextureSRV.GetAddressOf());
    context->PSSetSamplers(0, 1, m_pSampler.GetAddressOf());

    const float blendFactor[4] = {};
    context->OMSetBlendState(m_pBlendState.Get(), blendFactor, 0xffffffff);
    context->OMSetDepthStencilState(m_pDepthState.Get(), 0);
    context->RSSetState(m_pRasterizerState.Get());

    context->Draw(vertexCount, 0);

    // この後の描画に影響しないよう、既定に戻す
    context->OMSetBlendState(nullptr, nullptr, 0xffffffff);
    context->OMSetDepthStencilState(nullptr, 0);
    context->RSSetState(nullptr);
}

GlowRenderer& GlowRenderer::Instance()
{
    static GlowRenderer instance;
    return instance;
}
