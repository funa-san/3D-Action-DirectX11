#include "Engine/Graphics/Effect/PostProcess.h"

#include <iostream>
#include <string>
#include <algorithm>
#include <cmath>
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
   * @brief ワイド文字の文字列を、ログに出せる UTF-8 の文字列にする
   * @param text 変換する文字列
   * @return UTF-8 の文字列（変換できなければ空）
   */
    std::string ToUtf8(const wchar_t* text)
    {
        const int size = WideCharToMultiByte(CP_UTF8, 0, text, -1, nullptr, 0, nullptr, nullptr);
        if (size <= 1) return {};

        std::string result(static_cast<size_t>(size - 1), '\0');
        WideCharToMultiByte(CP_UTF8, 0, text, -1, result.data(), size, nullptr, nullptr);
        return result;
    }

    /**
     * @brief .cso を読み込んでピクセルシェーダーを生成する
     */
    bool CreatePSFromFile(ID3D11Device* device, const wchar_t* path, ID3D11PixelShader** outPS)
    {
        Microsoft::WRL::ComPtr<ID3DBlob> blob;
        if (FAILED(D3DReadFileToBlob(path, blob.GetAddressOf())))
        {
            std::cout << "[PostProcess Error] Failed to load shader: " << ToUtf8(path) << std::endl;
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
        std::cout << "[PostProcess Error] Failed to load VS_FullScreen.cso" << std::endl;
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

    m_startTime = std::chrono::steady_clock::now();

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
    const float rawSpeed = (std::max)(m_speedNormalized, m_debugSpeedOverride);
    const float boost = (std::max)(m_boostAmount, m_debugBoostOverride);

    // 効き始めの速さから最高速までを 0〜1 にし、立ち上がりのカーブを掛ける（既定値なら速度そのまま）
    const float start = std::clamp(m_settings.speedBlurStart, 0.0f, 0.95f);
    const float t = std::clamp((rawSpeed - start) / (1.0f - start), 0.0f, 1.0f);
    const float speed = std::pow(t, (std::max)(m_settings.speedBlurCurve, 0.1f));

    // 速度が乗るほどブラーが強くなり、ダッシュ中はさらに足す
    data.speedBlur = speed * m_settings.speedBlurScale + boost * m_settings.boostBlur;

    // 色収差は速度が出ている時かダッシュ中だけ発生させる（停止中は完全にゼロ）
    data.chromaticAberration = m_settings.chromaticAberration * speed + boost * m_settings.boostChromatic;

    data.gradeStrength = m_settings.gradeStrength;
    data.blurInnerRadius = m_settings.blurInnerRadius;
    data.blurOuterRadius = m_settings.blurOuterRadius;

    // 加速線もブラーと同じ速さのカーブで出し、ダッシュ中は足す（止まっている時は完全にゼロ）
    data.speedLines = m_settings.speedLineStrength * speed + boost * m_settings.boostSpeedLines;
    data.speedLineDensity = std::clamp(m_settings.speedLineDensity, 0.0f, 1.0f);

    // float の精度が落ちないよう1時間で巻き戻す（線を出し直すタイミングに使うだけなので、戻っても目立たない）
    const float elapsed = std::chrono::duration<float>(std::chrono::steady_clock::now() - m_startTime).count();
    data.time = std::fmod(elapsed, 3600.0f);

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

void PostProcess::SetBoost(float amount)
{
    m_boostAmount = std::clamp(amount, 0.0f, 1.0f);
}

void PostProcess::DrawDebugGUI()
{
    ImGui::Checkbox("ポストプロセスを使う", &m_settings.enabled);

    if (!m_settings.enabled)
    {
        ImGui::TextDisabled("（ポストプロセスを通さずに表示中）");
        return;
    }

    // 名前が切れないよう、スライダーは幅の55%にして残りを名前に使う
    // （途中で return する上の分岐より後で Push し、最後に必ず Pop する）
    ImGui::PushItemWidth(ImGui::GetContentRegionAvail().x * 0.55f);

    ImGui::SeparatorText("ブルーム（明るい部分のにじみ）");
    ImGui::SliderFloat("光り始める明るさ", &m_settings.bloomThreshold, 0.0f, 2.0f);
    ImGui::SliderFloat("境目のなめらかさ", &m_settings.bloomKnee, 0.01f, 1.0f);
    ImGui::SliderFloat("にじみの強さ", &m_settings.bloomIntensity, 0.0f, 2.0f);
    ImGui::SliderFloat("横への伸び", &m_settings.bloomStretch, 1.0f, 6.0f);

    ImGui::SeparatorText("色調");
    ImGui::SliderFloat("露出", &m_settings.exposure, 0.1f, 3.0f);
    ImGui::SliderFloat("彩度", &m_settings.saturation, 0.0f, 2.0f);
    ImGui::SliderFloat("コントラスト", &m_settings.contrast, 0.5f, 2.0f);
    ImGui::SliderFloat("ティール＆オレンジ", &m_settings.gradeStrength, 0.0f, 1.0f);

    ImGui::SeparatorText("加速時の演出");
    ImGui::SliderFloat("放射ブラーの強さ", &m_settings.speedBlurScale, 0.0f, 3.0f);
    ImGui::SliderFloat("ブラーなしの中心", &m_settings.blurInnerRadius, 0.0f, 0.9f);
    ImGui::SliderFloat("ブラーが最大になる半径", &m_settings.blurOuterRadius, 0.1f, 1.5f);
    ImGui::SliderFloat("色収差の強さ", &m_settings.chromaticAberration, 0.0f, 3.0f);
    ImGui::SliderFloat("効き始める速さ", &m_settings.speedBlurStart, 0.0f, 0.95f);
    ImGui::SliderFloat("立ち上がりのカーブ", &m_settings.speedBlurCurve, 0.2f, 4.0f);
    ImGui::SliderFloat("加速線の濃さ", &m_settings.speedLineStrength, 0.0f, 1.0f);
    ImGui::SliderFloat("加速線の数", &m_settings.speedLineDensity, 0.0f, 1.0f);

    // 実際に効いている量を確認できるようにする
    ImGui::Text("今の速度（演出の量）: %.2f", m_speedNormalized);
    ImGui::SliderFloat("プレビュー用の速度", &m_debugSpeedOverride, 0.0f, 1.0f);

    ImGui::SeparatorText("ダッシュ（アイテム）の演出");
    ImGui::SliderFloat("足す放射ブラー", &m_settings.boostBlur, 0.0f, 3.0f);
    ImGui::SliderFloat("足す色収差", &m_settings.boostChromatic, 0.0f, 3.0f);
    ImGui::SliderFloat("足す加速線", &m_settings.boostSpeedLines, 0.0f, 1.0f);
    ImGui::Text("今のダッシュの効き: %.2f", m_boostAmount);
    ImGui::SliderFloat("プレビュー用のダッシュ", &m_debugBoostOverride, 0.0f, 1.0f);

    ImGui::PopItemWidth();
}

namespace PostProcessAccess
{
    namespace { PostProcess* s_instance = nullptr; }

    void Register(PostProcess* instance) { s_instance = instance; }
    PostProcess* Get() { return s_instance; }
}