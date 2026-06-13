#include "SkyBox.h"
#include <d3dcompiler.h>
#include <DDSTextureLoader.h>

#pragma comment(lib, "d3dcompiler.lib")

struct SkyBoxBufferData {
    DirectX::XMMATRIX wvp;
    DirectX::XMFLOAT3 sunDir;
    float time;
    DirectX::XMFLOAT2 screenSize;
    float padding[2];
};

SkyBox::SkyBox() {}

SkyBox::~SkyBox()
{
    if (m_pVertexShader) m_pVertexShader->Release();
    if (m_pPixelShader) m_pPixelShader->Release();
    if (m_pInputLayout) m_pInputLayout->Release();
    if (m_pVertexBuffer) m_pVertexBuffer->Release();
    if (m_pIndexBuffer) m_pIndexBuffer->Release();
    if (m_pConstantBuffer) m_pConstantBuffer->Release();
    if (m_pRasterizerState) m_pRasterizerState->Release();
    if (m_pDepthStencilState) m_pDepthStencilState->Release();
    if (m_pTextureRV) m_pTextureRV->Release();
    if (m_pSampler) { m_pSampler->Release(); m_pSampler = nullptr; }
}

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
    device->CreateBuffer(&vbd, &initData, &m_pVertexBuffer);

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
    device->CreateBuffer(&ibd, &indexData, &m_pIndexBuffer);

    D3D11_BUFFER_DESC cbd = {};
    cbd.Usage = D3D11_USAGE_DYNAMIC;
    cbd.ByteWidth = sizeof(SkyBoxBufferData);
    cbd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    cbd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    device->CreateBuffer(&cbd, nullptr, &m_pConstantBuffer);

    HRESULT hr;
    ID3DBlob* pVSBlob = nullptr;
    ID3DBlob* pPSBlob = nullptr;

    // 頂点シェーダーの読み込み
    hr = D3DReadFileToBlob(L"Asset/Shader/VS_SkyBox.cso", &pVSBlob);
    if (FAILED(hr))
    {
        OutputDebugStringA("Failed to load VS_SkyBox.cso\n");
        return;
    }
    device->CreateVertexShader(pVSBlob->GetBufferPointer(), pVSBlob->GetBufferSize(), nullptr, &m_pVertexShader);

    // 入力レイアウトの作成
    D3D11_INPUT_ELEMENT_DESC layout[] = {
        { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 }
    };
    device->CreateInputLayout(layout, 1, pVSBlob->GetBufferPointer(), pVSBlob->GetBufferSize(), &m_pInputLayout);
    pVSBlob->Release(); // 使い終わったので解放

    // ピクセルシェーダーの読み込み
    hr = D3DReadFileToBlob(L"Asset/Shader/PS_SkyBox.cso", &pPSBlob);
    if (FAILED(hr))
    {
        OutputDebugStringA("Failed to load PS_SkyBox.cso\n");
        return;
    }
    device->CreatePixelShader(pPSBlob->GetBufferPointer(), pPSBlob->GetBufferSize(), nullptr, &m_pPixelShader);
    pPSBlob->Release(); // 使い終わったので解放

    // ラスタライザステートの作成
    D3D11_RASTERIZER_DESC rsDesc = {};
    rsDesc.FillMode = D3D11_FILL_SOLID;
    rsDesc.CullMode = D3D11_CULL_NONE; // キューブの内側を描画するためカリングを無効にする
    rsDesc.DepthClipEnable = TRUE;
    device->CreateRasterizerState(&rsDesc, &m_pRasterizerState);

    // 深度ステンシルステートの作成
    D3D11_DEPTH_STENCIL_DESC dsDesc = {};
    dsDesc.DepthEnable = TRUE;
    dsDesc.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO; // 深度値の上書きを防ぐ
    dsDesc.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;     // 深度値が「1.0」のときも描画するように設定
    device->CreateDepthStencilState(&dsDesc, &m_pDepthStencilState);

    // サンプラーステートの作成
    D3D11_SAMPLER_DESC samplerDesc = {};
    samplerDesc.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;

    // 端っこのピクセルを引っ張って引き伸ばす設定
    samplerDesc.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
    samplerDesc.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
    samplerDesc.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;

    samplerDesc.ComparisonFunc = D3D11_COMPARISON_NEVER;
    samplerDesc.MinLOD = 0;
    samplerDesc.MaxLOD = D3D11_FLOAT32_MAX;

    hr = device->CreateSamplerState(&samplerDesc, &m_pSampler);
    if (FAILED(hr))
    {
        OutputDebugStringA("Failed to CreateSamplerState for SkyBox\n");
        return;
    }
}

void SkyBox::Update(float time)
{
    m_time = time;
}

void SkyBox::Draw(ID3D11DeviceContext* context, const DirectX::XMMATRIX& view, const DirectX::XMMATRIX& proj)
{

    context->RSSetState(m_pRasterizerState);
    context->OMSetDepthStencilState(m_pDepthStencilState, 0);
    // 空が常にカメラに追従するように、ビュー行列から平行移動成分を削除
    DirectX::XMMATRIX viewNoTranslation = view;
    viewNoTranslation.r[3] = DirectX::XMVectorSet(0.0f, 0.0f, 0.0f, 1.0f);

    // 行列の計算 (World行列はスケーリングのみでOK)
    DirectX::XMMATRIX wvp = viewNoTranslation * proj;

    D3D11_MAPPED_SUBRESOURCE msr;
    context->Map(m_pConstantBuffer, 0, D3D11_MAP_WRITE_DISCARD, 0, &msr);
    SkyBoxBufferData* data = (SkyBoxBufferData*)msr.pData;
    data->wvp = DirectX::XMMatrixTranspose(wvp);
    data->sunDir = m_sunDir;
    data->time = m_time;
    data->screenSize = m_screenSize;
    context->Unmap(m_pConstantBuffer, 0);
    // テクスチャとサンプラーをピクセルシェーダーにバインド
    context->PSSetShaderResources(0, 1, &m_pTextureRV);
    context->PSSetSamplers(0, 1, &m_pSampler);

    UINT stride = sizeof(float) * 3;
    UINT offset = 0;
    context->IASetInputLayout(m_pInputLayout);
    context->IASetVertexBuffers(0, 1, &m_pVertexBuffer, &stride, &offset);
    context->IASetIndexBuffer(m_pIndexBuffer, DXGI_FORMAT_R32_UINT, 0);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

    context->VSSetShader(m_pVertexShader, nullptr, 0);
    context->PSSetShader(m_pPixelShader, nullptr, 0);
    context->VSSetConstantBuffers(0, 1, &m_pConstantBuffer);
    context->PSSetConstantBuffers(0, 1, &m_pConstantBuffer);

    context->DrawIndexed(36, 0, 0);

    // ステートの解除（他のオブジェクトに影響が出ないようにリセット）
    context->RSSetState(nullptr);
    context->OMSetDepthStencilState(nullptr, 0);
}

void SkyBox::LoadTexture(ID3D11Device* device, const std::wstring& fileName)
{
    if (m_pTextureRV) { m_pTextureRV->Release(); m_pTextureRV = nullptr; }
    DirectX::CreateDDSTextureFromFile(device, fileName.c_str(), nullptr, &m_pTextureRV);

    // Initと同じ設定で上書きするように統一
    if (m_pSampler) { m_pSampler->Release(); m_pSampler = nullptr; }

    D3D11_SAMPLER_DESC sampDesc = {};
    sampDesc.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sampDesc.AddressU = D3D11_TEXTURE_ADDRESS_WRAP;
    sampDesc.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
    sampDesc.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
    sampDesc.ComparisonFunc = D3D11_COMPARISON_NEVER;
    sampDesc.MinLOD = 0;
    sampDesc.MaxLOD = 0;
    device->CreateSamplerState(&sampDesc, &m_pSampler);
}