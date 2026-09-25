#include "SkyBox.h"

#include <iostream>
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
}

void SkyBox::Update(float time)
{
    m_time = time;
}

void SkyBox::Draw(ID3D11DeviceContext* context, const DirectX::XMMATRIX& view, const DirectX::XMMATRIX& proj)
{
    context->RSSetState(m_pRasterizerState.Get());
    context->OMSetDepthStencilState(m_pDepthStencilState.Get(), 0);

    // 空が常にカメラに追従するように、ビュー行列から平行移動成分を削除
    DirectX::XMMATRIX viewNoTranslation = view;
    viewNoTranslation.r[3] = DirectX::XMVectorSet(0.0f, 0.0f, 0.0f, 1.0f);

    // 行列の計算
    DirectX::XMMATRIX wvp = viewNoTranslation * proj;

    D3D11_MAPPED_SUBRESOURCE msr;
    context->Map(m_pConstantBuffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &msr);
    SkyBoxBufferData* data = (SkyBoxBufferData*)msr.pData;
    data->wvp = DirectX::XMMatrixTranspose(wvp);
    data->sunDir = m_sunDir;
    data->time = m_time;
    data->screenSize = m_screenSize;
    context->Unmap(m_pConstantBuffer.Get(), 0);

    // 配列を要求するバインド関数へは、ComPtrのまま渡せないので生ポインタに取り出す
    ID3D11ShaderResourceView* pSRV = m_pTextureRV.Get();
    ID3D11SamplerState* pSampler = m_pSampler.Get();
    ID3D11Buffer* pVB = m_pVertexBuffer.Get();
    ID3D11Buffer* pCB = m_pConstantBuffer.Get();

    // テクスチャとサンプラーをピクセルシェーダーにバインド
    context->PSSetShaderResources(0, 1, &pSRV);
    context->PSSetSamplers(0, 1, &pSampler);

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