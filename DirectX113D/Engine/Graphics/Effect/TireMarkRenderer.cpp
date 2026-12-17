#include "Engine/Graphics/Effect/TireMarkRenderer.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <d3dcompiler.h>
#include <imgui.h>

#pragma comment(lib, "d3dcompiler.lib")

using namespace DirectX;

namespace
{
    constexpr UINT BAND_TEX_WIDTH = 32;      ///< 帯の断面のテクスチャの幅
    constexpr float FADE_START_RATIO = 0.6f; ///< 寿命のこの割合を過ぎたら薄くなり始める

    /// @brief ゴムの色（真っ黒だと浮いて見えるので、少しだけ明るくする）
    constexpr float RUBBER_COLOR = 0.015f;
}

bool TireMarkRenderer::CreateBandTexture(ID3D11Device* device)
{
    std::array<uint32_t, BAND_TEX_WIDTH> pixels{};
    for (UINT x = 0; x < BAND_TEX_WIDTH; ++x)
    {
        // 真ん中は平らに濃く、両端の2割だけをなめらかに透明にする
        const float u = (x + 0.5f) / BAND_TEX_WIDTH;
        const float edge = std::clamp((std::min)(u, 1.0f - u) / 0.2f, 0.0f, 1.0f);
        const float alpha = edge * edge * (3.0f - 2.0f * edge);
        pixels[x] = (static_cast<uint32_t>(alpha * 255.0f) << 24) | 0x00FFFFFF; // 0xAABBGGRR
    }

    D3D11_TEXTURE2D_DESC desc = {};
    desc.Width = BAND_TEX_WIDTH;
    desc.Height = 1;
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_IMMUTABLE;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;

    D3D11_SUBRESOURCE_DATA initData = {};
    initData.pSysMem = pixels.data();
    initData.SysMemPitch = BAND_TEX_WIDTH * sizeof(uint32_t);

    Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
    if (FAILED(device->CreateTexture2D(&desc, &initData, texture.GetAddressOf()))) return false;
    return SUCCEEDED(device->CreateShaderResourceView(texture.Get(), nullptr, m_pTextureSRV.GetAddressOf()));
}

bool TireMarkRenderer::Init(ID3D11Device* device)
{
    if (!device) return false;
    if (m_pVertexBuffer) return true; // 2回目は何もしない

    // --- シェーダー（パーティクルと同じもの） ---
    Microsoft::WRL::ComPtr<ID3DBlob> vsBlob;
    Microsoft::WRL::ComPtr<ID3DBlob> psBlob;
    if (FAILED(D3DReadFileToBlob(L"Asset/Shader/VS_Particle.cso", vsBlob.GetAddressOf())) ||
        FAILED(D3DReadFileToBlob(L"Asset/Shader/PS_Particle.cso", psBlob.GetAddressOf())))
    {
        std::cout << "[TireMark Error] Failed to load the particle shaders" << std::endl;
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

    // --- インデックスバッファ（四角形の並びは変わらない） ---
    std::vector<uint32_t> indices;
    indices.reserve(MAX_SEGMENTS * 6);
    for (uint32_t i = 0; i < static_cast<uint32_t>(MAX_SEGMENTS); ++i)
    {
        const uint32_t v = i * 4;
        indices.insert(indices.end(), { v, v + 1, v + 2, v + 2, v + 1, v + 3 });
    }

    D3D11_BUFFER_DESC ibDesc = {};
    ibDesc.Usage = D3D11_USAGE_IMMUTABLE;
    ibDesc.ByteWidth = static_cast<UINT>(sizeof(uint32_t) * indices.size());
    ibDesc.BindFlags = D3D11_BIND_INDEX_BUFFER;
    D3D11_SUBRESOURCE_DATA ibData = {};
    ibData.pSysMem = indices.data();
    if (FAILED(device->CreateBuffer(&ibDesc, &ibData, m_pIndexBuffer.GetAddressOf()))) return false;

    // --- 定数バッファ ---
    D3D11_BUFFER_DESC cbDesc = {};
    cbDesc.Usage = D3D11_USAGE_DEFAULT;
    cbDesc.ByteWidth = sizeof(XMMATRIX);
    cbDesc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    if (FAILED(device->CreateBuffer(&cbDesc, nullptr, m_pConstantBuffer.GetAddressOf()))) return false;

    // --- 半透明の合成 ---
    D3D11_BLEND_DESC blendDesc = {};
    auto& target = blendDesc.RenderTarget[0];
    target.BlendEnable = TRUE;
    target.SrcBlend = D3D11_BLEND_SRC_ALPHA;
    target.DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
    target.BlendOp = D3D11_BLEND_OP_ADD;
    target.SrcBlendAlpha = D3D11_BLEND_ONE;
    target.DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
    target.BlendOpAlpha = D3D11_BLEND_OP_ADD;
    target.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    if (FAILED(device->CreateBlendState(&blendDesc, m_pBlendState.GetAddressOf()))) return false;

    // --- 深度：物には隠れるが、痕同士や後から描く車を消さないよう書き込まない ---
    D3D11_DEPTH_STENCIL_DESC dsDesc = {};
    dsDesc.DepthEnable = TRUE;
    dsDesc.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
    dsDesc.DepthFunc = D3D11_COMPARISON_LESS;
    if (FAILED(device->CreateDepthStencilState(&dsDesc, m_pDepthState.GetAddressOf()))) return false;

    // --- ラスタライザー：帯の向きで裏返っても描き、遠くで地面とちらつかないよう少しだけ手前に寄せる ---
    D3D11_RASTERIZER_DESC rsDesc = {};
    rsDesc.FillMode = D3D11_FILL_SOLID;
    rsDesc.CullMode = D3D11_CULL_NONE;
    rsDesc.DepthClipEnable = TRUE;
    rsDesc.DepthBias = -16;
    rsDesc.SlopeScaledDepthBias = -1.0f;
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

    if (!CreateBandTexture(device)) return false;

    // --- 頂点バッファ（毎フレーム書き換える）。最後に作り、これがあれば全部そろっている印にする ---
    D3D11_BUFFER_DESC vbDesc = {};
    vbDesc.Usage = D3D11_USAGE_DYNAMIC;
    vbDesc.ByteWidth = sizeof(MarkVertex) * MAX_SEGMENTS * 4;
    vbDesc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    vbDesc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    return SUCCEEDED(device->CreateBuffer(&vbDesc, nullptr, m_pVertexBuffer.GetAddressOf()));
}

void TireMarkRenderer::Add(const TireMarkSegment& segment)
{
    m_marks[m_nextIndex] = { segment, m_nowSec };
    m_nextIndex = (m_nextIndex + 1) % MAX_SEGMENTS;
    m_count = (std::min)(m_count + 1, MAX_SEGMENTS);
}

void TireMarkRenderer::Clear()
{
    m_nextIndex = 0;
    m_count = 0;
    m_nowSec = 0.0f;
}

void TireMarkRenderer::Draw(ID3D11DeviceContext* context, const XMMATRIX& view, const XMMATRIX& proj)
{
    if (!context || !m_pVertexBuffer || m_count == 0) return;

    D3D11_MAPPED_SUBRESOURCE mapped;
    if (FAILED(context->Map(m_pVertexBuffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) return;

    MarkVertex* vertices = static_cast<MarkVertex*>(mapped.pData);
    int quadCount = 0;

    // 新しい方から順に見る。足した順に並んでいるので、寿命が切れた痕に当たったら、その先は全部切れている
    for (int i = 1; i <= m_count; ++i)
    {
        const Mark& mark = m_marks[(m_nextIndex - i + MAX_SEGMENTS) % MAX_SEGMENTS];
        const float lifeRatio = (m_nowSec - mark.bornSec) / m_settings.lifeSec;
        if (lifeRatio >= 1.0f) break;

        const float fade = std::clamp((1.0f - lifeRatio) / (1.0f - FADE_START_RATIO), 0.0f, 1.0f);
        const float alpha = m_settings.opacity * fade;

        const TireMarkSegment& s = mark.segment;
        const XMFLOAT4 fromColor = { RUBBER_COLOR, RUBBER_COLOR, RUBBER_COLOR, alpha * s.fromStrength };
        const XMFLOAT4 toColor = { RUBBER_COLOR, RUBBER_COLOR, RUBBER_COLOR, alpha * s.toStrength };

        MarkVertex* quad = vertices + quadCount * 4;
        quad[0] = { s.fromLeft,  { 0.0f, 0.5f }, fromColor };
        quad[1] = { s.fromRight, { 1.0f, 0.5f }, fromColor };
        quad[2] = { s.toLeft,    { 0.0f, 0.5f }, toColor };
        quad[3] = { s.toRight,   { 1.0f, 0.5f }, toColor };
        ++quadCount;
    }

    context->Unmap(m_pVertexBuffer.Get(), 0);
    if (quadCount == 0) return;

    const XMMATRIX viewProj = XMMatrixTranspose(view * proj);
    context->UpdateSubresource(m_pConstantBuffer.Get(), 0, nullptr, &viewProj, 0, 0);

    const UINT stride = sizeof(MarkVertex);
    const UINT offset = 0;
    context->IASetInputLayout(m_pInputLayout.Get());
    context->IASetVertexBuffers(0, 1, m_pVertexBuffer.GetAddressOf(), &stride, &offset);
    context->IASetIndexBuffer(m_pIndexBuffer.Get(), DXGI_FORMAT_R32_UINT, 0);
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

    context->DrawIndexed(static_cast<UINT>(quadCount * 6), 0, 0);

    // この後の描画に影響しないよう、既定に戻す
    context->OMSetBlendState(nullptr, nullptr, 0xffffffff);
    context->OMSetDepthStencilState(nullptr, 0);
    context->RSSetState(nullptr);
}

void TireMarkRenderer::DrawDebugGUI()
{
    ImGui::PushItemWidth(ImGui::GetContentRegionAvail().x * 0.55f);
    ImGui::SliderFloat("濃さ##TireMark", &m_settings.opacity, 0.0f, 1.0f);
    ImGui::SliderFloat("幅##TireMark", &m_settings.width, 5.0f, 60.0f, "%.0f");
    ImGui::SliderFloat("残る時間##TireMark", &m_settings.lifeSec, 1.0f, 60.0f, "%.0f 秒");
    ImGui::PopItemWidth();

    if (ImGui::Button("既定に戻す##TireMark"))
    {
        m_settings = Settings{};
    }
}

TireMarkRenderer& TireMarkRenderer::Instance()
{
    static TireMarkRenderer instance;
    return instance;
}
