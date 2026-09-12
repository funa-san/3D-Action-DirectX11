#include "PostProcess.h"

#include <algorithm>
#include <d3dcompiler.h>
#include <imgui.h>

#pragma comment(lib, "d3dcompiler.lib")

using namespace DirectX;

namespace
{
    // ブルームのぼかしを行う解像度の分母（4なら1/4サイズ）
    // 小さくするほど軽く、光の広がりも大きくなる
    constexpr UINT BLOOM_DOWNSCALE = 4;

    /**
     * @brief .cso を読み込んでピクセルシェーダーを生成する
     */
    bool CreatePSFromFile(ID3D11Device* device, const wchar_t* path, ID3D11PixelShader** outPS)
    {
        Microsoft::WRL::ComPtr<ID3DBlob> blob;
        if (FAILED(D3DReadFileToBlob(path, blob.GetAddressOf())))
        {
            OutputDebugStringW(L"[PostProcess] Failed to load shader: ");
            OutputDebugStringW(path);
            OutputDebugStringW(L"\n");
            return false;
        }
        return SUCCEEDED(device->CreatePixelShader(blob->GetBufferPointer(), blob->GetBufferSize(), nullptr, outPS));
    }
}

bool PostProcess::ScratchTarget::Create(ID3D11Device* device, UINT width, UINT height)
{
    D3D11_TEXTURE2D_DESC desc = {};
    desc.Width = width;
    desc.Height = height;
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    // ブルームの途中経過も1.0を超える明るさを保持したいのでHDR形式にする
    desc.Format = DXGI_FORMAT_R16G16B16A16_FLOAT;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;

    if (FAILED(device->CreateTexture2D(&desc, nullptr, texture.ReleaseAndGetAddressOf()))) return false;
    if (FAILED(device->CreateRenderTargetView(texture.Get(), nullptr, rtv.ReleaseAndGetAddressOf()))) return false;
    if (FAILED(device->CreateShaderResourceView(texture.Get(), nullptr, srv.ReleaseAndGetAddressOf()))) return false;

    return true;
}

bool PostProcess::Init(ID3D11Device* device, UINT width, UINT height)
{
    if (!device) return false;

    // 多重初期化によるリソースリークを防ぐ
    if (m_pFullScreenVS) return true;

    // --- 頂点シェーダー ---
    Microsoft::WRL::ComPtr<ID3DBlob> pVSBlob;
    if (FAILED(D3DReadFileToBlob(L"Asset/Shader/VS_FullScreen.cso", pVSBlob.GetAddressOf())))
    {
        OutputDebugStringA("[PostProcess] Failed to load VS_FullScreen.cso\n");
        return false;
    }
    if (FAILED(device->CreateVertexShader(pVSBlob->GetBufferPointer(), pVSBlob->GetBufferSize(), nullptr, m_pFullScreenVS.GetAddressOf())))
    {
        return false;
    }

    // --- ピクセルシェーダー群 ---
    if (!CreatePSFromFile(device, L"Asset/Shader/PS_Copy.cso", m_pCopyPS.GetAddressOf())) return false;
    if (!CreatePSFromFile(device, L"Asset/Shader/PS_BloomExtract.cso", m_pBloomExtractPS.GetAddressOf())) return false;
    if (!CreatePSFromFile(device, L"Asset/Shader/PS_BloomBlur.cso", m_pBloomBlurPS.GetAddressOf())) return false;
    if (!CreatePSFromFile(device, L"Asset/Shader/PS_Composite.cso", m_pCompositePS.GetAddressOf())) return false;

    // --- サンプラー ---
    // ぼかしで隣を舐めるためリニア補間、画面外は端の色で止める
    D3D11_SAMPLER_DESC sampDesc = {};
    sampDesc.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sampDesc.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
    sampDesc.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
    sampDesc.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    sampDesc.ComparisonFunc = D3D11_COMPARISON_NEVER;
    sampDesc.MaxLOD = D3D11_FLOAT32_MAX;
    if (FAILED(device->CreateSamplerState(&sampDesc, m_pSampler.GetAddressOf()))) return false;

    // --- ラスタライザ ---
    // 全画面三角形の巻き方向に依存しないよう、カリングを無効にする
    D3D11_RASTERIZER_DESC rsDesc = {};
    rsDesc.FillMode = D3D11_FILL_SOLID;
    rsDesc.CullMode = D3D11_CULL_NONE;
    rsDesc.DepthClipEnable = TRUE;
    if (FAILED(device->CreateRasterizerState(&rsDesc, m_pRasterizerState.GetAddressOf()))) return false;

    // --- 定数バッファ ---
    D3D11_BUFFER_DESC cbDesc = {};
    cbDesc.Usage = D3D11_USAGE_DEFAULT;
    cbDesc.ByteWidth = sizeof(PostProcessBufferData);
    cbDesc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    if (FAILED(device->CreateBuffer(&cbDesc, nullptr, m_pConstantBuffer.GetAddressOf()))) return false;

    // --- ブルーム用の縮小バッファ ---
    m_bloomWidth = width / BLOOM_DOWNSCALE;
    m_bloomHeight = height / BLOOM_DOWNSCALE;
    if (!m_bloomA.Create(device, m_bloomWidth, m_bloomHeight)) return false;
    if (!m_bloomB.Create(device, m_bloomWidth, m_bloomHeight)) return false;

    return true;
}

void PostProcess::UpdateConstantBuffer(ID3D11DeviceContext* context, const XMFLOAT2& blurDirection)
{
    PostProcessBufferData data;
    data.blurDirection = blurDirection;
    data.bloomThreshold = m_settings.bloomThreshold;
    data.bloomKnee = m_settings.bloomKnee;
    data.bloomIntensity = m_settings.bloomIntensity;
    data.exposure = m_settings.exposure;
    data.saturation = m_settings.saturation;
    data.contrast = m_settings.contrast;

    // シーンが設定した値と、デバッグ用プレビューの大きい方を採用する
    const float speed = (std::max)(m_speedNormalized, m_debugSpeedOverride);

    // 速度が乗るほどブラーが強くなる
    data.speedBlur = speed * m_settings.speedBlurScale;

    // 色収差は速度が出ている時だけ発生させる（停止中は完全にゼロ）
    data.chromaticAberration = m_settings.chromaticAberration * speed;

    data.gradeStrength = m_settings.gradeStrength;
    data.blurInnerRadius = m_settings.blurInnerRadius;

    context->UpdateSubresource(m_pConstantBuffer.Get(), 0, nullptr, &data, 0, 0);
}

void PostProcess::DrawPass(ID3D11DeviceContext* context, ID3D11PixelShader* ps,
    ID3D11RenderTargetView* dest, float x, float y, float width, float height)
{
    context->OMSetRenderTargets(1, &dest, nullptr);

    D3D11_VIEWPORT vp = {};
    vp.TopLeftX = x;
    vp.TopLeftY = y;
    vp.Width = width;
    vp.Height = height;
    vp.MinDepth = 0.0f;
    vp.MaxDepth = 1.0f;
    context->RSSetViewports(1, &vp);

    context->PSSetShader(ps, nullptr, 0);
    context->Draw(3, 0);

    // 次のパスで同じテクスチャを描画先にできるよう、入力から必ず外す
    ID3D11ShaderResourceView* nullSRVs[2] = { nullptr, nullptr };
    context->PSSetShaderResources(0, 2, nullSRVs);
}

void PostProcess::Apply(ID3D11DeviceContext* context, ID3D11ShaderResourceView* source,
    ID3D11RenderTargetView* dest, const ScreenLayout& layout) 
{
    if (!context || !source || !dest || !m_pFullScreenVS) return;

    // --- 全パス共通の設定 ---
    // 頂点シェーダーがSV_VertexIDから座標を作るため、入力アセンブラは空でよい
    context->IASetInputLayout(nullptr);
    context->IASetVertexBuffers(0, 0, nullptr, nullptr, nullptr);
    context->IASetIndexBuffer(nullptr, DXGI_FORMAT_UNKNOWN, 0);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

    context->VSSetShader(m_pFullScreenVS.Get(), nullptr, 0);
    context->RSSetState(m_pRasterizerState.Get());

    // 直前の3D描画で半透明ブレンドが残っている可能性があるため、不透明に戻す
    context->OMSetBlendState(nullptr, nullptr, 0xffffffff);

    ID3D11SamplerState* samp = m_pSampler.Get();
    context->PSSetSamplers(0, 1, &samp);

    ID3D11Buffer* pCB = m_pConstantBuffer.Get();
    context->PSSetConstantBuffers(0, 1, &pCB);

    // --- 無効時は素通し（効果の有無を比較するため） ---
    if (!m_settings.enabled)
    {
        UpdateConstantBuffer(context, { 0.0f, 0.0f });
        context->PSSetShaderResources(0, 1, &source);
        DrawPass(context, m_pCopyPS.Get(), dest, layout.offsetX, layout.offsetY, layout.width, layout.height);
        context->RSSetState(nullptr);
        return;
    }

    const float texelU = 1.0f / static_cast<float>(m_bloomWidth);
    const float texelV = 1.0f / static_cast<float>(m_bloomHeight);
    const float bloomW = static_cast<float>(m_bloomWidth);
    const float bloomH = static_cast<float>(m_bloomHeight);

    // --- 明るい部分を1/4解像度へ抽出 ---
    UpdateConstantBuffer(context, { 0.0f, 0.0f });
    context->PSSetShaderResources(0, 1, &source);
    DrawPass(context, m_pBloomExtractPS.Get(), m_bloomA.rtv.Get(), 0.0f, 0.0f, bloomW, bloomH);

    // --- 横方向のぼかし ---
    UpdateConstantBuffer(context, { texelU * m_settings.bloomStretch, 0.0f });
    ID3D11ShaderResourceView* srvA = m_bloomA.srv.Get();
    context->PSSetShaderResources(0, 1, &srvA);
    DrawPass(context, m_pBloomBlurPS.Get(), m_bloomB.rtv.Get(), 0.0f, 0.0f, bloomW, bloomH);

    // --- 縦方向のぼかし ---
    UpdateConstantBuffer(context, { 0.0f, texelV });
    ID3D11ShaderResourceView* srvB = m_bloomB.srv.Get();
    context->PSSetShaderResources(0, 1, &srvB);
    DrawPass(context, m_pBloomBlurPS.Get(), m_bloomA.rtv.Get(), 0.0f, 0.0f, bloomW, bloomH);

    // --- 合成・トーンマップ・色調補正 ---
    UpdateConstantBuffer(context, { 0.0f, 0.0f });
    ID3D11ShaderResourceView* finalSRVs[2] = { source, m_bloomA.srv.Get() };
    context->PSSetShaderResources(0, 2, finalSRVs);
    DrawPass(context, m_pCompositePS.Get(), dest, layout.offsetX, layout.offsetY, layout.width, layout.height);

    context->RSSetState(nullptr);
}

void PostProcess::SetSpeed(float normalized)
{
    m_speedNormalized = std::clamp(normalized, 0.0f, 1.0f);
}

void PostProcess::DrawDebugGUI()
{
    ImGui::Checkbox("Enable Post Process", &m_settings.enabled);

    if (!m_settings.enabled)
    {
        ImGui::TextDisabled("(post process is bypassed)");
        return;
    }

    ImGui::SeparatorText("Bloom");
    ImGui::SliderFloat("Threshold", &m_settings.bloomThreshold, 0.0f, 2.0f);
    ImGui::SliderFloat("Knee", &m_settings.bloomKnee, 0.01f, 1.0f);
    ImGui::SliderFloat("Intensity", &m_settings.bloomIntensity, 0.0f, 2.0f);
    ImGui::SliderFloat("Stretch (Anamorphic)", &m_settings.bloomStretch, 1.0f, 6.0f);

    ImGui::SeparatorText("Tone / Grade");
    ImGui::SliderFloat("Exposure", &m_settings.exposure, 0.1f, 3.0f);
    ImGui::SliderFloat("Saturation", &m_settings.saturation, 0.0f, 2.0f);
    ImGui::SliderFloat("Contrast", &m_settings.contrast, 0.5f, 2.0f);
    ImGui::SliderFloat("Teal & Orange", &m_settings.gradeStrength, 0.0f, 1.0f);

    ImGui::SeparatorText("Speed Effects");
    ImGui::SliderFloat("Radial Blur", &m_settings.speedBlurScale, 0.0f, 3.0f);
    ImGui::SliderFloat("Blur Inner Radius", &m_settings.blurInnerRadius, 0.0f, 0.9f);
    ImGui::SliderFloat("Chromatic Aberration", &m_settings.chromaticAberration, 0.0f, 3.0f);

    // 実際に効いている量を確認できるようにする
    ImGui::Text("Scene Speed: %.2f", m_speedNormalized);
    ImGui::SliderFloat("Preview Speed", &m_debugSpeedOverride, 0.0f, 1.0f);
}

namespace PostProcessAccess
{
    namespace { PostProcess* s_instance = nullptr; }

    void Register(PostProcess* instance) { s_instance = instance; }
    PostProcess* Get() { return s_instance; }
}