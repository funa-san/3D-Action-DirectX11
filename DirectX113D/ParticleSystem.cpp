#include "ParticleSystem.h"

#include <iostream>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <d3dcompiler.h>
#include <random>
#include <vector>

#pragma comment(lib, "d3dcompiler.lib")

using namespace DirectX;

namespace
{
    // 煙テクスチャの一辺のピクセル数
    constexpr UINT SMOKE_TEX_SIZE = 64;

    // 発生のばらつきに使う乱数
    std::mt19937 g_random{ std::random_device{}() };

    float RandomRange(float minValue, float maxValue)
    {
        std::uniform_real_distribution<float> dist(minValue, maxValue);
        return dist(g_random);
    }
}

bool ParticleSystem::CreateSmokeTexture(ID3D11Device* device)
{
    std::vector<uint32_t> pixels(SMOKE_TEX_SIZE * SMOKE_TEX_SIZE);

    for (UINT y = 0; y < SMOKE_TEX_SIZE; ++y)
    {
        for (UINT x = 0; x < SMOKE_TEX_SIZE; ++x)
        {
            // 中心からの距離を 0.0（中心）～1.0（外周）に正規化する
            const float dx = (x + 0.5f) / SMOKE_TEX_SIZE - 0.5f;
            const float dy = (y + 0.5f) / SMOKE_TEX_SIZE - 0.5f;
            const float dist = std::sqrt(dx * dx + dy * dy) * 2.0f;

            // 外周へ向かってなめらかに透明にする（二乗して中心を濃く）
            float alpha = std::clamp(1.0f - dist, 0.0f, 1.0f);
            alpha *= alpha;

            const uint32_t a = static_cast<uint32_t>(alpha * 255.0f);

            // R8G8B8A8_UNORM はリトルエンディアンで 0xAABBGGRR の並びになる
            pixels[y * SMOKE_TEX_SIZE + x] = (a << 24) | 0x00FFFFFF;
        }
    }

    D3D11_TEXTURE2D_DESC desc = {};
    desc.Width = SMOKE_TEX_SIZE;
    desc.Height = SMOKE_TEX_SIZE;
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;

    D3D11_SUBRESOURCE_DATA initData = {};
    initData.pSysMem = pixels.data();
    initData.SysMemPitch = SMOKE_TEX_SIZE * sizeof(uint32_t);

    Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
    if (FAILED(device->CreateTexture2D(&desc, &initData, texture.GetAddressOf()))) return false;
    if (FAILED(device->CreateShaderResourceView(texture.Get(), nullptr, m_pTextureSRV.GetAddressOf()))) return false;

    return true;
}

bool ParticleSystem::Init(ID3D11Device* device)
{
    if (!device) return false;

    // 多重初期化によるリソースリークを防ぐ
    if (m_pVertexShader) return true;

    // --- シェーダー ---
    Microsoft::WRL::ComPtr<ID3DBlob> pVSBlob;
    if (FAILED(D3DReadFileToBlob(L"Asset/Shader/VS_Particle.cso", pVSBlob.GetAddressOf())))
    {
        std::cout << "[Particle Error] Failed to load VS_Particle.cso" << std::endl;
        return false;
    }
    if (FAILED(device->CreateVertexShader(pVSBlob->GetBufferPointer(), pVSBlob->GetBufferSize(), nullptr, m_pVertexShader.GetAddressOf()))) return false;

    Microsoft::WRL::ComPtr<ID3DBlob> pPSBlob;
    if (FAILED(D3DReadFileToBlob(L"Asset/Shader/PS_Particle.cso", pPSBlob.GetAddressOf())))
    {
        std::cout << "[Particle Error] Failed to load PS_Particle.cso" << std::endl;
        return false;
    }
    if (FAILED(device->CreatePixelShader(pPSBlob->GetBufferPointer(), pPSBlob->GetBufferSize(), nullptr, m_pPixelShader.GetAddressOf()))) return false;

    // --- 入力レイアウト ---
    const D3D11_INPUT_ELEMENT_DESC layout[] =
    {
        { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT,    0,  0, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT,       0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "COLOR",    0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 20, D3D11_INPUT_PER_VERTEX_DATA, 0 },
    };
    if (FAILED(device->CreateInputLayout(layout, _countof(layout), pVSBlob->GetBufferPointer(), pVSBlob->GetBufferSize(), m_pInputLayout.GetAddressOf()))) return false;

    // --- 頂点バッファ（毎フレーム書き換えるので動的） ---
    D3D11_BUFFER_DESC vbDesc = {};
    vbDesc.Usage = D3D11_USAGE_DYNAMIC;
    vbDesc.ByteWidth = sizeof(ParticleVertex) * MAX_PARTICLES * 4;
    vbDesc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    vbDesc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    if (FAILED(device->CreateBuffer(&vbDesc, nullptr, m_pVertexBuffer.GetAddressOf()))) return false;

    // --- インデックスバッファ ---
    std::vector<uint32_t> indices(MAX_PARTICLES * 6);
    for (int i = 0; i < MAX_PARTICLES; ++i)
    {
        const uint32_t v = i * 4;
        indices[i * 6 + 0] = v + 0;
        indices[i * 6 + 1] = v + 1;
        indices[i * 6 + 2] = v + 2;
        indices[i * 6 + 3] = v + 2;
        indices[i * 6 + 4] = v + 1;
        indices[i * 6 + 5] = v + 3;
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

    // --- ブレンドステート ---
    D3D11_BLEND_DESC blendDesc = {};
    blendDesc.RenderTarget[0].BlendEnable = TRUE;
    blendDesc.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
    blendDesc.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
    blendDesc.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
    blendDesc.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
    blendDesc.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
    blendDesc.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
    blendDesc.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    if (FAILED(device->CreateBlendState(&blendDesc, m_pBlendState.GetAddressOf()))) return false;

    // --- 深度ステート ---
    // 地形には隠れてほしいので深度テストは有効のまま、
    // パーティクル同士が互いを消さないよう深度書き込みだけを止める
    D3D11_DEPTH_STENCIL_DESC dsDesc = {};
    dsDesc.DepthEnable = TRUE;
    dsDesc.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
    dsDesc.DepthFunc = D3D11_COMPARISON_LESS;
    if (FAILED(device->CreateDepthStencilState(&dsDesc, m_pDepthState.GetAddressOf()))) return false;

    // --- サンプラー ---
    D3D11_SAMPLER_DESC sampDesc = {};
    sampDesc.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sampDesc.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
    sampDesc.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
    sampDesc.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    sampDesc.ComparisonFunc = D3D11_COMPARISON_NEVER;
    sampDesc.MaxLOD = D3D11_FLOAT32_MAX;
    if (FAILED(device->CreateSamplerState(&sampDesc, m_pSampler.GetAddressOf()))) return false;

    if (!CreateSmokeTexture(device)) return false;

    return true;
}

ParticleSystem::Particle* ParticleSystem::Allocate()
{
    // 直前に確保した位置から探し始めることで、毎回先頭から走査するのを避ける
    for (int i = 0; i < MAX_PARTICLES; ++i)
    {
        const int index = (m_searchStart + i) % MAX_PARTICLES;
        if (!m_particles[index].active)
        {
            m_searchStart = (index + 1) % MAX_PARTICLES;
            return &m_particles[index];
        }
    }
    return nullptr; // 上限に達している
}

void ParticleSystem::EmitTireSmoke(const XMFLOAT3& pos, const XMFLOAT3& carVelocity, float intensity)
{
    intensity = std::clamp(intensity, 0.0f, 1.0f);
    if (intensity <= 0.0f) return;

    Particle* p = Allocate();
    if (!p) return;

    p->active = true;

    // 発生位置を少しばらつかせて、一直線に並んで見えないようにする
    p->pos = {
        pos.x + RandomRange(-8.0f, 8.0f),
        pos.y + RandomRange(0.0f, 6.0f),
        pos.z + RandomRange(-8.0f, 8.0f)
    };

    // 車の進行と逆向きに少し流しつつ、上へ舞い上がらせる
    p->velocity = {
        -carVelocity.x * 0.25f + RandomRange(-6.0f, 6.0f),
        RandomRange(8.0f, 20.0f),
        -carVelocity.z * 0.25f + RandomRange(-6.0f, 6.0f)
    };

    p->lifeMax = RandomRange(0.5f, 0.9f);
    p->life = p->lifeMax;

    // 滑りが強いほど大きく濃い煙になる
    p->startSize = RandomRange(18.0f, 30.0f) * (0.6f + 0.4f * intensity);
    p->endSize = p->startSize * RandomRange(2.5f, 3.5f);

    const float gray = RandomRange(0.75f, 0.92f);
    p->color = { gray, gray, gray, 0.45f * intensity };
}

void ParticleSystem::Update(float dt)
{
    for (auto& p : m_particles)
    {
        if (!p.active) continue;

        p.life -= dt;
        if (p.life <= 0.0f)
        {
            p.active = false;
            continue;
        }

        p.pos.x += p.velocity.x * dt;
        p.pos.y += p.velocity.y * dt;
        p.pos.z += p.velocity.z * dt;

        // 空気抵抗で徐々に勢いを失わせる
        const float drag = std::exp(-1.5f * dt);
        p.velocity.x *= drag;
        p.velocity.z *= drag;
        p.velocity.y *= drag;
    }
}

void ParticleSystem::Clear()
{
    for (auto& p : m_particles)
    {
        p.active = false;
    }
}

int ParticleSystem::GetActiveCount() const
{
    int count = 0;
    for (const auto& p : m_particles)
    {
        if (p.active) ++count;
    }
    return count;
}

void ParticleSystem::Draw(ID3D11DeviceContext* context, const XMMATRIX& view, const XMMATRIX& proj)
{
    if (!context || !m_pVertexShader) return;

    // ビュー行列の転置から、カメラの右方向と上方向を取り出す
    // これを使って四角形を組むと、常にカメラへ正対したビルボードになる
    XMFLOAT4X4 v;
    XMStoreFloat4x4(&v, view);
    const XMVECTOR camRight = XMVectorSet(v._11, v._21, v._31, 0.0f);
    const XMVECTOR camUp = XMVectorSet(v._12, v._22, v._32, 0.0f);

    D3D11_MAPPED_SUBRESOURCE mapped;
    if (FAILED(context->Map(m_pVertexBuffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) return;

    ParticleVertex* vertices = static_cast<ParticleVertex*>(mapped.pData);
    int quadCount = 0;

    for (const auto& p : m_particles)
    {
        if (!p.active) continue;

        // 寿命の進行度（0:発生直後 ～ 1:消滅直前）
        const float t = 1.0f - (p.life / p.lifeMax);

        const float size = p.startSize + (p.endSize - p.startSize) * t;
        const float half = size * 0.5f;

        // 出現時に素早く現れ、消えるときはゆっくり薄くなる
        const float fadeIn = std::min(t / 0.15f, 1.0f);
        const float alpha = p.color.w * fadeIn * (1.0f - t);

        const XMVECTOR center = XMVectorSet(p.pos.x, p.pos.y, p.pos.z, 0.0f);
        const XMVECTOR right = XMVectorScale(camRight, half);
        const XMVECTOR up = XMVectorScale(camUp, half);

        const XMVECTOR corners[4] =
        {
            XMVectorSubtract(XMVectorAdd(center, up), right), // 左上
            XMVectorAdd(XMVectorAdd(center, up), right),      // 右上
            XMVectorSubtract(XMVectorSubtract(center, up), right), // 左下
            XMVectorAdd(XMVectorSubtract(center, up), right), // 右下
        };
        const XMFLOAT2 uvs[4] = { {0,0}, {1,0}, {0,1}, {1,1} };

        for (int i = 0; i < 4; ++i)
        {
            ParticleVertex& vtx = vertices[quadCount * 4 + i];
            XMStoreFloat3(&vtx.pos, corners[i]);
            vtx.uv = uvs[i];
            vtx.color = { p.color.x, p.color.y, p.color.z, alpha };
        }

        ++quadCount;
    }

    context->Unmap(m_pVertexBuffer.Get(), 0);

    if (quadCount == 0) return;

    // --- 描画ステートの設定 ---
    const XMMATRIX viewProj = XMMatrixTranspose(view * proj);
    context->UpdateSubresource(m_pConstantBuffer.Get(), 0, nullptr, &viewProj, 0, 0);

    UINT stride = sizeof(ParticleVertex);
    UINT offset = 0;
    ID3D11Buffer* pVB = m_pVertexBuffer.Get();

    context->IASetInputLayout(m_pInputLayout.Get());
    context->IASetVertexBuffers(0, 1, &pVB, &stride, &offset);
    context->IASetIndexBuffer(m_pIndexBuffer.Get(), DXGI_FORMAT_R32_UINT, 0);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

    context->VSSetShader(m_pVertexShader.Get(), nullptr, 0);
    context->PSSetShader(m_pPixelShader.Get(), nullptr, 0);

    ID3D11Buffer* pCB = m_pConstantBuffer.Get();
    context->VSSetConstantBuffers(0, 1, &pCB);

    ID3D11ShaderResourceView* pSRV = m_pTextureSRV.Get();
    context->PSSetShaderResources(0, 1, &pSRV);

    ID3D11SamplerState* pSamp = m_pSampler.Get();
    context->PSSetSamplers(0, 1, &pSamp);

    const float blendFactor[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
    context->OMSetBlendState(m_pBlendState.Get(), blendFactor, 0xffffffff);
    context->OMSetDepthStencilState(m_pDepthState.Get(), 0);

    context->DrawIndexed(quadCount * 6, 0, 0);

    // 後続の描画に影響しないようステートを戻す
    context->OMSetBlendState(nullptr, nullptr, 0xffffffff);
    context->OMSetDepthStencilState(nullptr, 0);
}