//#include "DebugDraw.h"
//#include <d3dcompiler.h>
//
//#pragma comment(lib, "d3dcompiler.lib")
//
//DebugDraw::~DebugDraw()
//{
//    if (m_constantBuffer) m_constantBuffer->Release();
//    if (m_vertexBuffer)   m_vertexBuffer->Release();
//    if (m_inputLayout)    m_inputLayout->Release();
//    if (m_pixelShader)    m_pixelShader->Release();
//    if (m_vertexShader)   m_vertexShader->Release();
//}
//
//bool DebugDraw::Init(ID3D11Device* device)
//{
//    ID3DBlob* vsBlob = nullptr;
//    ID3DBlob* psBlob = nullptr;
//
//    // シェーダーのコンパイル（パスは環境に合わせて調整してください）
//    D3DCompileFromFile(L"Asset/Shader/VS_DebugLine.cso", nullptr, nullptr, "main", "vs_5_0", 0, 0, &vsBlob, nullptr);
//    D3DCompileFromFile(L"Asset/Shader/PS_DebugLine.hlsl", nullptr, nullptr, "main", "ps_5_0", 0, 0, &psBlob, nullptr);
//
//    if (!vsBlob || !psBlob) return false;
//
//    device->CreateVertexShader(vsBlob->GetBufferPointer(), vsBlob->GetBufferSize(), nullptr, &m_vertexShader);
//    device->CreatePixelShader(psBlob->GetBufferPointer(), psBlob->GetBufferSize(), nullptr, &m_pixelShader);
//
//    // 入力レイアウトの設定
//    D3D11_INPUT_ELEMENT_DESC layout[] = {
//        { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT,    0, 0,  D3D11_INPUT_PER_VERTEX_DATA, 0 },
//        { "COLOR",    0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0 }
//    };
//    device->CreateInputLayout(layout, 2, vsBlob->GetBufferPointer(), vsBlob->GetBufferSize(), &m_inputLayout);
//    vsBlob->Release(); psBlob->Release();
//
//    // 動的頂点バッファの作成（CPUから毎フレーム書き換えられるようにする）
//    D3D11_BUFFER_DESC vbDesc = {};
//    vbDesc.ByteWidth = sizeof(Vertex) * MAX_LINES * 2;
//    vbDesc.Usage = D3D11_USAGE_DYNAMIC;
//    vbDesc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
//    vbDesc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
//    device->CreateBuffer(&vbDesc, nullptr, &m_vertexBuffer);
//
//    // 定数バッファ（行列用）の作成
//    D3D11_BUFFER_DESC cbDesc = {};
//    cbDesc.ByteWidth = sizeof(DirectX::XMMATRIX);
//    cbDesc.Usage = D3D11_USAGE_DEFAULT;
//    cbDesc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
//    device->CreateBuffer(&cbDesc, nullptr, &m_constantBuffer);
//
//    return true;
//}
//
//void DebugDraw::AddLine(const DirectX::XMFLOAT3& p0, const DirectX::XMFLOAT3& p1, const DirectX::XMFLOAT4& color)
//{
//    if (m_lineVertices.size() >= MAX_LINES * 2) return;
//    m_lineVertices.push_back({ p0, color });
//    m_lineVertices.push_back({ p1, color });
//}
//
//void DebugDraw::Draw(ID3D11DeviceContext* context, DirectX::XMMATRIX viewMatrix, DirectX::XMMATRIX projMatrix)
//{
//    if (m_lineVertices.empty()) return;
//
//    // 行列の更新
//    DirectX::XMMATRIX vp = DirectX::XMMatrixTranspose(viewMatrix * projMatrix);
//    context->UpdateSubresource(m_constantBuffer, 0, nullptr, &vp, 0, 0);
//
//    // 頂点バッファの中身を今フレームの線のデータに書き換える
//    D3D11_MAPPED_SUBRESOURCE mappedResource;
//    context->Map(m_vertexBuffer, 0, D3D11_MAP_WRITE_DISCARD, 0, &mappedResource);
//    memcpy(mappedResource.pData, m_lineVertices.data(), sizeof(Vertex) * m_lineVertices.size());
//    context->Unmap(m_vertexBuffer, 0);
//
//    // パイプラインの設定と描画
//    UINT stride = sizeof(Vertex);
//    UINT offset = 0;
//    context->IASetInputLayout(m_inputLayout);
//    context->IASetVertexBuffers(0, 1, &m_vertexBuffer, &stride, &offset);
//    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_LINELIST);
//    context->VSSetShader(m_vertexShader, nullptr, 0);
//    context->VSSetConstantBuffers(0, 1, &m_constantBuffer);
//    context->PSSetShader(m_pixelShader, nullptr, 0);
//
//    context->Draw((UINT)m_lineVertices.size(), 0);
//
//    // 描画が終わったらリストを空にする
//    m_lineVertices.clear();
//}