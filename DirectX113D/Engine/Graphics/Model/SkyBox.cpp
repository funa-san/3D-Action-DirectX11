#include "Engine/Graphics/Model/SkyBox.h"
#include "Engine/Graphics/LightingManager.h"
#include "Engine/Graphics/Effect/PostProcess.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <d3dcompiler.h>
#include <WICTextureLoader.h>

#pragma comment(lib, "d3dcompiler.lib")

/// @brief 空のシェーダーへ送る値（Shader/SkyCommon.hlsli の SkyBoxBuffer と同じ並び）
struct SkyBoxBufferData {
    DirectX::XMMATRIX invViewProj; ///< 画面の位置 → 視線の向き

    float rotation;                ///< パノラマ画像の回転（1 で1周）
    float brightness;              ///< 明るさの倍率（ガンマ空間の色に掛ける値）
    float exposure;                ///< ポストプロセスの露出
    float toneMapCompensation;     ///< 1: 後段のトーンマップを打ち消す 0: 打ち消さない

    float horizonMinY;             ///< 視線の高さの下限（これより下は地平線ぎわの色にする）
    float padding[3];
};
static_assert(sizeof(SkyBoxBufferData) == 96, "SkyBoxBufferData must match SkyBoxBuffer in SkyCommon.hlsli.");

namespace
{
    constexpr float HORIZON_MIN_Y = 0.03f;  ///< 約1.7°。これより下は画像の地平線ぎわの色で埋める
    constexpr float NIGHT_BRIGHTNESS = 0.03f; ///< 夜（timeOfDay = 1）の明るさ（線形の値。旧来の空と同じ暗さ）
    constexpr float GAMMA = 2.2f;
}

void SkyBox::Init(ID3D11Device* device)
{
    D3D11_BUFFER_DESC cbd = {};
    cbd.Usage = D3D11_USAGE_DYNAMIC;
    cbd.ByteWidth = sizeof(SkyBoxBufferData);
    cbd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    cbd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    device->CreateBuffer(&cbd, nullptr, m_pConstantBuffer.ReleaseAndGetAddressOf());

    // 頂点シェーダー（頂点バッファを使わず、頂点番号から全画面の三角形を作るので入力レイアウトはいらない）
    Microsoft::WRL::ComPtr<ID3DBlob> pVSBlob;
    if (FAILED(D3DReadFileToBlob(L"Asset/Shader/VS_SkyBox.cso", pVSBlob.GetAddressOf())))
    {
        std::cout << "[SkyBox Error] Failed to load VS_SkyBox.cso" << std::endl;
        return;
    }
    device->CreateVertexShader(pVSBlob->GetBufferPointer(), pVSBlob->GetBufferSize(), nullptr, m_pVertexShader.ReleaseAndGetAddressOf());

    Microsoft::WRL::ComPtr<ID3DBlob> pPSBlob;
    if (FAILED(D3DReadFileToBlob(L"Asset/Shader/PS_SkyBox.cso", pPSBlob.GetAddressOf())))
    {
        std::cout << "[SkyBox Error] Failed to load PS_SkyBox.cso" << std::endl;
        return;
    }
    device->CreatePixelShader(pPSBlob->GetBufferPointer(), pPSBlob->GetBufferSize(), nullptr, m_pPixelShader.ReleaseAndGetAddressOf());

    D3D11_RASTERIZER_DESC rsDesc = {};
    rsDesc.FillMode = D3D11_FILL_SOLID;
    rsDesc.CullMode = D3D11_CULL_NONE;
    rsDesc.DepthClipEnable = TRUE;
    device->CreateRasterizerState(&rsDesc, m_pRasterizerState.ReleaseAndGetAddressOf());

    D3D11_DEPTH_STENCIL_DESC dsDesc = {};
    dsDesc.DepthEnable = TRUE;
    dsDesc.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO; // 深度値の上書きを防ぐ
    dsDesc.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;     // 深度値が「1.0」のときも描画するように設定
    device->CreateDepthStencilState(&dsDesc, m_pDepthStencilState.ReleaseAndGetAddressOf());

    // 横（経度）は一周つながるので繰り返し、縦（緯度）は天頂・真下で止める
    D3D11_SAMPLER_DESC samplerDesc = {};
    samplerDesc.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    samplerDesc.AddressU = D3D11_TEXTURE_ADDRESS_WRAP;
    samplerDesc.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
    samplerDesc.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    samplerDesc.ComparisonFunc = D3D11_COMPARISON_NEVER;
    samplerDesc.MaxLOD = D3D11_FLOAT32_MAX;
    device->CreateSamplerState(&samplerDesc, m_pSkySampler.ReleaseAndGetAddressOf());

    LoadSkyTexture(device, LightingManager::Instance().GetSettings().skyTexture);
}

bool SkyBox::LoadSkyTexture(ID3D11Device* device, const std::string& path)
{
    m_loadedTexturePath = path; // 失敗しても毎フレーム読み直さないよう、試したパスを覚えておく
    m_pSkySRV.Reset();

    // ミップは作らない（シェーダーはいちばん細かい段しか読まないので、メモリと読み込み時間の無駄になる）
    const std::wstring widePath = std::filesystem::path(path).wstring();
    if (FAILED(DirectX::CreateWICTextureFromFile(device, widePath.c_str(), nullptr, m_pSkySRV.GetAddressOf())))
    {
        std::cout << "[SkyBox Error] Failed to load sky texture: " << path << std::endl;
        return false;
    }
    return true;
}

void SkyBox::Draw(ID3D11DeviceContext* context, const DirectX::XMMATRIX& view, const DirectX::XMMATRIX& proj)
{
    if (!m_pConstantBuffer || !m_pVertexShader || !m_pPixelShader || !m_pSkySampler) return;

    const LightingManager::Settings& settings = LightingManager::Instance().GetSettings();

    // Inspector などで画像のパスが変わったら読み直す
    if (settings.skyTexture != m_loadedTexturePath)
    {
        Microsoft::WRL::ComPtr<ID3D11Device> device;
        context->GetDevice(device.GetAddressOf());
        LoadSkyTexture(device.Get(), settings.skyTexture);
    }
    if (!m_pSkySRV) return;

    // 空が常にカメラに追従するように、ビュー行列から平行移動成分を削除し、画面 → 向きの逆行列を作る
    DirectX::XMMATRIX viewNoTranslation = view;
    viewNoTranslation.r[3] = DirectX::XMVectorSet(0.0f, 0.0f, 0.0f, 1.0f);
    const DirectX::XMMATRIX invViewProj = DirectX::XMMatrixInverse(nullptr, viewNoTranslation * proj);

    // 後段の露出とトーンマップを打ち消すための値（ポストプロセスを切っている時は打ち消さない）
    PostProcess* postProcess = PostProcessAccess::Get();
    const bool isToneMapped = (postProcess != nullptr) && postProcess->GetSettings().enabled;

    // 明るさ：空の明るさ × 時間帯の暗さ（どちらも線形の倍率）を、ガンマ空間の色に掛ける値へ直す
    const float linearScale = (std::max)(settings.skyBrightness, 0.0f)
        * std::lerp(1.0f, NIGHT_BRIGHTNESS, std::clamp(settings.timeOfDay, 0.0f, 1.0f));
    const float rotationTurns = std::fmod(settings.skyRotationDeg / 360.0f, 1.0f);

    D3D11_MAPPED_SUBRESOURCE msr;
    if (FAILED(context->Map(m_pConstantBuffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &msr))) return;
    SkyBoxBufferData* data = static_cast<SkyBoxBufferData*>(msr.pData);
    data->invViewProj = DirectX::XMMatrixTranspose(invViewProj);
    data->rotation = rotationTurns;
    data->brightness = std::pow(linearScale, 1.0f / GAMMA);
    data->exposure = isToneMapped ? (std::max)(postProcess->GetSettings().exposure, 0.01f) : 1.0f;
    data->toneMapCompensation = isToneMapped ? 1.0f : 0.0f;
    data->horizonMinY = HORIZON_MIN_Y;
    data->padding[0] = data->padding[1] = data->padding[2] = 0.0f;
    context->Unmap(m_pConstantBuffer.Get(), 0);

    context->RSSetState(m_pRasterizerState.Get());
    context->OMSetDepthStencilState(m_pDepthStencilState.Get(), 0);

    // t0/s0: パノラマ画像
    ID3D11ShaderResourceView* pSRV = m_pSkySRV.Get();
    ID3D11SamplerState* pSampler = m_pSkySampler.Get();
    context->PSSetShaderResources(0, 1, &pSRV);
    context->PSSetSamplers(0, 1, &pSampler);

    // 頂点バッファなしで、頂点番号 0〜2 の三角形を1枚描く
    context->IASetInputLayout(nullptr);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

    ID3D11Buffer* pCB = m_pConstantBuffer.Get();
    context->VSSetShader(m_pVertexShader.Get(), nullptr, 0);
    context->PSSetShader(m_pPixelShader.Get(), nullptr, 0);
    context->VSSetConstantBuffers(0, 1, &pCB);
    context->PSSetConstantBuffers(0, 1, &pCB);

    context->Draw(3, 0);

    // ステートを既定へ戻す
    context->RSSetState(nullptr);
    context->OMSetDepthStencilState(nullptr, 0);
}
