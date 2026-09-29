#include "SkyBox.h"
#include "LightingManager.h"
#include "PostProcess.h"

#include <algorithm>
#include <iostream>
#include <d3dcompiler.h>
#include <DDSTextureLoader.h>
#include <cmath>
#include <random>
#include <vector>

#pragma comment(lib, "d3dcompiler.lib")

/// @brief 空のシェーダーへ送る値（PS_SkyBox.hlsl の SkyBoxBuffer と同じ並び）
struct SkyBoxBufferData {
    DirectX::XMMATRIX wvp;
    DirectX::XMFLOAT3 sunDir;      ///< 地面から太陽へ向かう向き
    float timeOfDay;               ///< 0:昼 ～ 1:夜
    float brightness;              ///< 空の明るさの倍率
    float haze;                    ///< もやの濃さの倍率
    float useAtmosphere;           ///< 1: 式で描く 0: 写真を貼る
    float exposure;                ///< ポストプロセスの露出
    float toneMapCompensation;     ///< 1: 後段のトーンマップを打ち消す 0: 打ち消さない
    float cloudCoverage;           ///< 雲の量（0 で雲なし）
    float cloudScale;              ///< 雲のノイズの細かさ（1km あたりの目の数）
    float cloudDensity;            ///< 雲の濃さ
    DirectX::XMFLOAT3 cloudOffset; ///< 雲の模様のずらし量（ノイズの目の単位）
    float padding;
};
static_assert(sizeof(SkyBoxBufferData) % 16 == 0, "Constant buffer size must be a multiple of 16 bytes.");

SkyBox::SkyBox() {}

void SkyBox::Init(ID3D11Device* device)
{
    struct Vertex { float x, y, z; };

    // キューブの頂点 (中心が0,0,0)
    Vertex vertices[] = {
        { -1.0f,  1.0f, -1.0f }, {  1.0f,  1.0f, -1.0f },
        {  1.0f,  1.0f,  1.0f }, { -1.0f,  1.0f,  1.0f },
        { -1.0f, -1.0f, -1.0f }, {  1.0f, -1.0f, -1.0f },
        {  1.0f, -1.0f,  1.0f }, { -1.0f, -1.0f,  1.0f }
    };

    D3D11_BUFFER_DESC vbd = {};
    vbd.Usage = D3D11_USAGE_DEFAULT;
    vbd.ByteWidth = sizeof(vertices);
    vbd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    D3D11_SUBRESOURCE_DATA initData = { vertices, 0, 0 };
    device->CreateBuffer(&vbd, &initData, m_pVertexBuffer.ReleaseAndGetAddressOf());

    // カメラがキューブの内側にあるため、内側から見て時計回りになるようにインデックスを定義
    unsigned int indices[] = {
        3, 1, 0, 2, 1, 3, // Top
        0, 5, 4, 1, 5, 0, // Front
        3, 4, 7, 0, 4, 3, // Left
        1, 6, 5, 2, 6, 1, // Right
        2, 7, 6, 3, 7, 2, // Back
        4, 5, 6, 4, 6, 7  // Bottom
    };

    D3D11_BUFFER_DESC ibd = {};
    ibd.Usage = D3D11_USAGE_DEFAULT;
    ibd.ByteWidth = sizeof(indices);
    ibd.BindFlags = D3D11_BIND_INDEX_BUFFER;
    D3D11_SUBRESOURCE_DATA indexData = { indices, 0, 0 };
    device->CreateBuffer(&ibd, &indexData, m_pIndexBuffer.ReleaseAndGetAddressOf());

    D3D11_BUFFER_DESC cbd = {};
    cbd.Usage = D3D11_USAGE_DYNAMIC;
    cbd.ByteWidth = sizeof(SkyBoxBufferData);
    cbd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    cbd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    device->CreateBuffer(&cbd, nullptr, m_pConstantBuffer.ReleaseAndGetAddressOf());

    HRESULT hr;
    ID3DBlob* pVSBlob = nullptr;
    ID3DBlob* pPSBlob = nullptr;

    // 頂点シェーダーの読み込み
    hr = D3DReadFileToBlob(L"Asset/Shader/VS_SkyBox.cso", &pVSBlob);
    if (FAILED(hr))
    {
        std::cout << "[SkyBox Error] Failed to load VS_SkyBox.cso" << std::endl;
        return;
    }
    device->CreateVertexShader(pVSBlob->GetBufferPointer(), pVSBlob->GetBufferSize(), nullptr, m_pVertexShader.ReleaseAndGetAddressOf());

    // 入力レイアウトの作成
    D3D11_INPUT_ELEMENT_DESC layout[] = {
        { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 }
    };
    device->CreateInputLayout(layout, 1, pVSBlob->GetBufferPointer(), pVSBlob->GetBufferSize(), m_pInputLayout.ReleaseAndGetAddressOf());
    pVSBlob->Release(); // 使い終わったので解放

    // ピクセルシェーダーの読み込み
    hr = D3DReadFileToBlob(L"Asset/Shader/PS_SkyBox.cso", &pPSBlob);
    if (FAILED(hr))
    {
        std::cout << "[SkyBox Error] Failed to load PS_SkyBox.cso" << std::endl;
        return;
    }
    device->CreatePixelShader(pPSBlob->GetBufferPointer(), pPSBlob->GetBufferSize(), nullptr, m_pPixelShader.ReleaseAndGetAddressOf());
    pPSBlob->Release(); // 使い終わったので解放

    // ラスタライザステートの作成
    D3D11_RASTERIZER_DESC rsDesc = {};
    rsDesc.FillMode = D3D11_FILL_SOLID;
    rsDesc.CullMode = D3D11_CULL_NONE; // キューブの内側を描画するためカリングを無効にする
    rsDesc.DepthClipEnable = TRUE;
    device->CreateRasterizerState(&rsDesc, m_pRasterizerState.ReleaseAndGetAddressOf());

    // 深度ステンシルステートの作成
    D3D11_DEPTH_STENCIL_DESC dsDesc = {};
    dsDesc.DepthEnable = TRUE;
    dsDesc.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO; // 深度値の上書きを防ぐ
    dsDesc.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;     // 深度値が「1.0」のときも描画するように設定
    device->CreateDepthStencilState(&dsDesc, m_pDepthStencilState.ReleaseAndGetAddressOf());

    // サンプラーステートの作成
    D3D11_SAMPLER_DESC samplerDesc = {};
    samplerDesc.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;

    // U方向(横)はパノラマが繋がるようにWRAP（ループ）させる
    samplerDesc.AddressU = D3D11_TEXTURE_ADDRESS_WRAP;

    // V(縦)とW(奥)は極部分がおかしくならないようCLAMPのままにする
    samplerDesc.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
    samplerDesc.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;

    samplerDesc.ComparisonFunc = D3D11_COMPARISON_NEVER;
    samplerDesc.MinLOD = 0;
    samplerDesc.MaxLOD = D3D11_FLOAT32_MAX;

    hr = device->CreateSamplerState(&samplerDesc, m_pSampler.ReleaseAndGetAddressOf());
    if (FAILED(hr))
    {
        std::cout << "[SkyBox Error] Failed to create the sampler state." << std::endl;
        return;
    }

    // 雲のノイズ用の乱数テクスチャ（失敗しても空は描けるので、雲が出ないだけにする）
    if (!CreateCloudNoise(device))
    {
        std::cout << "[SkyBox Error] Failed to create the cloud noise texture." << std::endl;
    }
    m_startTime = std::chrono::steady_clock::now();
}

bool SkyBox::CreateCloudNoise(ID3D11Device* device)
{
    // 256x256 の乱数。R には G を (37, 17) ずらした値を入れておく
    // （シェーダーは z を1つ進むごとに (37, 17) ずらして読むので、隣の z の値も1回の読み込みで R から取れる）
    constexpr int SIZE = 256;
    constexpr int SHIFT_X = 37;
    constexpr int SHIFT_Y = 17;

    std::mt19937 random(12345); // 毎回同じ模様にするため、種は固定する（形を変えるのは「別の雲にする」のずらし）
    std::uniform_int_distribution<int> dist(0, 255);
    std::vector<uint8_t> base(SIZE * SIZE);
    for (uint8_t& value : base)
    {
        value = static_cast<uint8_t>(dist(random));
    }

    std::vector<uint8_t> texels(SIZE * SIZE * 2);
    for (int y = 0; y < SIZE; ++y)
    {
        for (int x = 0; x < SIZE; ++x)
        {
            const int shiftedX = (x + SHIFT_X) % SIZE;
            const int shiftedY = (y + SHIFT_Y) % SIZE;
            texels[(y * SIZE + x) * 2 + 0] = base[shiftedY * SIZE + shiftedX]; // R: 隣の z の値
            texels[(y * SIZE + x) * 2 + 1] = base[y * SIZE + x];               // G: この z の値
        }
    }

    D3D11_TEXTURE2D_DESC desc = {};
    desc.Width = SIZE;
    desc.Height = SIZE;
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_R8G8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_IMMUTABLE;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;

    D3D11_SUBRESOURCE_DATA initData = { texels.data(), SIZE * 2, 0 };
    Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
    if (FAILED(device->CreateTexture2D(&desc, &initData, texture.GetAddressOf()))) return false;
    if (FAILED(device->CreateShaderResourceView(texture.Get(), nullptr, m_pNoiseSRV.ReleaseAndGetAddressOf()))) return false;

    // 繰り返して並べ、線形補間で読む（ノイズがなめらかにつながるように）
    D3D11_SAMPLER_DESC samplerDesc = {};
    samplerDesc.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    samplerDesc.AddressU = D3D11_TEXTURE_ADDRESS_WRAP;
    samplerDesc.AddressV = D3D11_TEXTURE_ADDRESS_WRAP;
    samplerDesc.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
    samplerDesc.ComparisonFunc = D3D11_COMPARISON_NEVER;
    samplerDesc.MaxLOD = D3D11_FLOAT32_MAX;
    return SUCCEEDED(device->CreateSamplerState(&samplerDesc, m_pNoiseSampler.ReleaseAndGetAddressOf()));
}

void SkyBox::Update(float time)
{
    m_time = time;
}

void SkyBox::Draw(ID3D11DeviceContext* context, const DirectX::XMMATRIX& view, const DirectX::XMMATRIX& proj)
{
    if (!m_pConstantBuffer || !m_pVertexShader || !m_pPixelShader) return;

    // 空が常にカメラに追従するように、ビュー行列から平行移動成分を削除
    DirectX::XMMATRIX viewNoTranslation = view;
    viewNoTranslation.r[3] = DirectX::XMVectorSet(0.0f, 0.0f, 0.0f, 1.0f);

    // 行列の計算
    DirectX::XMMATRIX wvp = viewNoTranslation * proj;

    // 太陽の向きと時間帯は、3Dモデルの光と同じ LightingManager から取る（空の太陽と光の向きが必ずそろう）
    const LightingManager& lighting = LightingManager::Instance();
    const LightingManager::Settings& settings = lighting.GetSettings();

    // 後段の露出とトーンマップを打ち消すための値（ポストプロセスを切っている時は打ち消さない）
    PostProcess* postProcess = PostProcessAccess::Get();
    const bool isToneMapped = (postProcess != nullptr) && postProcess->GetSettings().enabled;

    // 雲の模様のずらし量：「別の雲にする」の分と、風で流れる分（経過時間 × 速さ）を足す
    // ノイズは 256 目で一周するので、その範囲に収めて、長く遊んでも小数の精度が落ちないようにする
    constexpr float NOISE_PERIOD = 256.0f;
    const DirectX::XMFLOAT3 WIND_DIRECTION = { 0.857f, 0.0f, 0.514f }; // 雲が流れる向き（水平）
    const float cloudScale = 1.0f / (std::max)(settings.cloudSizeKm, 0.1f);
    const float elapsedSec = std::chrono::duration<float>(std::chrono::steady_clock::now() - m_startTime).count();
    const float windCells = elapsedSec * settings.cloudWindSpeed * cloudScale;
    const float seed = settings.cloudSeed;
    const DirectX::XMFLOAT3 cloudOffset = {
        std::fmod(seed + WIND_DIRECTION.x * windCells, NOISE_PERIOD),
        std::fmod(seed * 0.37f, NOISE_PERIOD),
        std::fmod(seed * 1.71f + WIND_DIRECTION.z * windCells, NOISE_PERIOD)
    };
    const bool showClouds = settings.cloudsEnabled && m_pNoiseSRV && m_pNoiseSampler;

    D3D11_MAPPED_SUBRESOURCE msr;
    if (FAILED(context->Map(m_pConstantBuffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &msr))) return;
    SkyBoxBufferData* data = static_cast<SkyBoxBufferData*>(msr.pData);
    data->wvp = DirectX::XMMatrixTranspose(wvp);
    data->sunDir = lighting.GetSunDirection();
    data->timeOfDay = settings.timeOfDay;
    data->brightness = settings.skyBrightness;
    data->haze = settings.skyHaze;
    data->useAtmosphere = settings.useAtmosphereSky ? 1.0f : 0.0f;
    data->exposure = isToneMapped ? (std::max)(postProcess->GetSettings().exposure, 0.01f) : 1.0f;
    data->toneMapCompensation = isToneMapped ? 1.0f : 0.0f;
    data->cloudCoverage = showClouds ? settings.cloudCoverage : 0.0f;
    data->cloudScale = cloudScale;
    data->cloudDensity = settings.cloudDensity;
    data->cloudOffset = cloudOffset;
    data->padding = 0.0f;
    context->Unmap(m_pConstantBuffer.Get(), 0);

    context->RSSetState(m_pRasterizerState.Get());
    context->OMSetDepthStencilState(m_pDepthStencilState.Get(), 0);

    // t0/s0: 写真の空、t1/s1: 雲のノイズ
    ID3D11ShaderResourceView* srvs[2] = { m_pTextureRV.Get(), m_pNoiseSRV.Get() };
    ID3D11SamplerState* samplers[2] = { m_pSampler.Get(), m_pNoiseSampler.Get() };
    context->PSSetShaderResources(0, 2, srvs);
    context->PSSetSamplers(0, 2, samplers);

    ID3D11Buffer* pVB = m_pVertexBuffer.Get();
    ID3D11Buffer* pCB = m_pConstantBuffer.Get();

    UINT stride = sizeof(float) * 3;
    UINT offset = 0;
    context->IASetInputLayout(m_pInputLayout.Get());
    context->IASetVertexBuffers(0, 1, &pVB, &stride, &offset);
    context->IASetIndexBuffer(m_pIndexBuffer.Get(), DXGI_FORMAT_R32_UINT, 0);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

    context->VSSetShader(m_pVertexShader.Get(), nullptr, 0);
    context->PSSetShader(m_pPixelShader.Get(), nullptr, 0);
    context->VSSetConstantBuffers(0, 1, &pCB);
    context->PSSetConstantBuffers(0, 1, &pCB);

    context->DrawIndexed(36, 0, 0);

    // ステートを既定へ戻す
    context->RSSetState(nullptr);
    context->OMSetDepthStencilState(nullptr, 0);
}

void SkyBox::LoadTexture(ID3D11Device* device, const std::wstring& fileName)
{
    DirectX::CreateDDSTextureFromFile(device, fileName.c_str(), nullptr, m_pTextureRV.ReleaseAndGetAddressOf());
}