#include "Engine/Graphics/RenderTexture.h"

bool RenderTexture::Init(ID3D11Device* device, UINT width, UINT height, UINT sampleCount)
{
    if (!device || width == 0 || height == 0) return false;

    // 多重初期化でリソースが解放されずに漏れるのを防ぐ
    if (m_pColorTexture) return true;

    m_width = width;
    m_height = height;

    // --- MSAA付きのカラーバッファ ---
    // HDR形式にしておくことで、1.0を超える明るさの情報を保持できる
    // （ブルームやトーンマップはこの情報が無いと綺麗に出せない）
    D3D11_TEXTURE2D_DESC colorDesc = {};
    colorDesc.Width = width;
    colorDesc.Height = height;
    colorDesc.MipLevels = 1;
    colorDesc.ArraySize = 1;
    colorDesc.Format = m_format;
    colorDesc.SampleDesc.Count = sampleCount;
    colorDesc.SampleDesc.Quality = 0;
    colorDesc.Usage = D3D11_USAGE_DEFAULT;
    colorDesc.BindFlags = D3D11_BIND_RENDER_TARGET;

    if (FAILED(device->CreateTexture2D(&colorDesc, nullptr, m_pColorTexture.GetAddressOf()))) return false;
    if (FAILED(device->CreateRenderTargetView(m_pColorTexture.Get(), nullptr, m_pRTV.GetAddressOf()))) return false;

    // --- MSAA付きの深度バッファ ---
    D3D11_TEXTURE2D_DESC depthDesc = {};
    depthDesc.Width = width;
    depthDesc.Height = height;
    depthDesc.MipLevels = 1;
    depthDesc.ArraySize = 1;
    depthDesc.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
    depthDesc.SampleDesc.Count = sampleCount;
    depthDesc.SampleDesc.Quality = 0;
    depthDesc.Usage = D3D11_USAGE_DEFAULT;
    depthDesc.BindFlags = D3D11_BIND_DEPTH_STENCIL;

    if (FAILED(device->CreateTexture2D(&depthDesc, nullptr, m_pDepthTexture.GetAddressOf()))) return false;
    if (FAILED(device->CreateDepthStencilView(m_pDepthTexture.Get(), nullptr, m_pDSV.GetAddressOf()))) return false;

    // --- 解決先 ---
    // MSAAテクスチャはそのままサンプリングできないため、転送先を別途用意する
    D3D11_TEXTURE2D_DESC resolvedDesc = colorDesc;
    resolvedDesc.SampleDesc.Count = 1;
    resolvedDesc.SampleDesc.Quality = 0;
    resolvedDesc.BindFlags = D3D11_BIND_SHADER_RESOURCE;

    if (FAILED(device->CreateTexture2D(&resolvedDesc, nullptr, m_pResolvedTexture.GetAddressOf()))) return false;
    if (FAILED(device->CreateShaderResourceView(m_pResolvedTexture.Get(), nullptr, m_pSRV.GetAddressOf()))) return false;

    return true;
}

void RenderTexture::Begin(ID3D11DeviceContext* context, const float clearColor[4])
{
    if (!context || !m_pRTV) return;

    ID3D11RenderTargetView* rtv = m_pRTV.Get();
    context->OMSetRenderTargets(1, &rtv, m_pDSV.Get());

    context->ClearRenderTargetView(m_pRTV.Get(), clearColor);
    context->ClearDepthStencilView(m_pDSV.Get(), D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 1.0f, 0);

    D3D11_VIEWPORT vp = {};
    vp.Width = static_cast<float>(m_width);
    vp.Height = static_cast<float>(m_height);
    vp.MinDepth = 0.0f;
    vp.MaxDepth = 1.0f;
    context->RSSetViewports(1, &vp);
}

void RenderTexture::Resolve(ID3D11DeviceContext* context)
{
    if (!context || !m_pColorTexture || !m_pResolvedTexture) return;

    // 描画先として使ったまま入力にはできないので、先にターゲットを外す
    ID3D11RenderTargetView* nullRTV = nullptr;
    context->OMSetRenderTargets(1, &nullRTV, nullptr);

    // MSAAの複数サンプルを1つのピクセルにまとめる
    context->ResolveSubresource(m_pResolvedTexture.Get(), 0, m_pColorTexture.Get(), 0, m_format);
}