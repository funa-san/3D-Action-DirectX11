#include "Model.h"

#include <iostream>
#include <fstream>
#include <iterator>
#include <filesystem>
#include <d3dcompiler.h>
#include <WICTextureLoader.h>

#pragma comment(lib, "d3dcompiler.lib")

/**
 * @brief バイナリファイル(.mymesh)内に格納されているマテリアル単位の区切り情報
 * @details C++の構造体メモリレイアウトとバイナリの書き出し順序が一致していることを前提としています。
 */
struct BinaryMeshSubset {
    uint32_t materialIndex; ///< 適用するテクスチャのインデックス
    uint32_t indexStart;    ///< 描画を開始するインデックスバッファのオフセット
    uint32_t indexCount;    ///< このサブセットで描画するインデックス数
};

bool Model::SetupCommonResources(ID3D11Device* device)
{
    // 定数バッファの作成（CPUからGPUへ行列等のデータを送るための窓口）
    D3D11_BUFFER_DESC cbd = { sizeof(ConstantBuffer), D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER, 0, 0, 0 };
    if (FAILED(device->CreateBuffer(&cbd, nullptr, &m_pConstantBuffer))) return false;

    // サンプラーステートの作成（テクスチャのピクセルをどう補間して拡大縮小するかを設定）
    D3D11_SAMPLER_DESC sampDesc = {};
    sampDesc.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR; // 線形補間（バイリニア）で滑らかに
    sampDesc.AddressU = sampDesc.AddressV = sampDesc.AddressW = D3D11_TEXTURE_ADDRESS_WRAP; // UVが1.0を超えたらリピート
    if (FAILED(device->CreateSamplerState(&sampDesc, &m_pSamplerState))) return false;

    // 半透明合成（アルファブレンド）用のステート作成
    // 加算合成ではなく、一般的な「アルファ値に基づく透過合成（SrcAlpha + InvSrcAlpha）」を設定
    D3D11_BLEND_DESC blendDesc = {};
    blendDesc.RenderTarget[0].BlendEnable = TRUE;
    blendDesc.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
    blendDesc.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
    blendDesc.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
    blendDesc.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
    blendDesc.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ZERO;
    blendDesc.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
    blendDesc.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    if (FAILED(device->CreateBlendState(&blendDesc, m_pBlendState.GetAddressOf()))) return false;

    // シェーダーのロードと入力レイアウトの作成
    return SUCCEEDED(LoadShader(device));
}

bool Model::Init(ID3D11Device* device, const std::string& filepath)
{
    // テクスチャが無いマテリアル用のフォールバック（純白テクスチャ）を事前生成
    if (!CreateWhiteTexture(device)) return false;

    // シェーダーや定数バッファなど、すべてのモデルで共通するリソースをセットアップ
    if (!SetupCommonResources(device)) return false;

    // 独自のバイナリフォーマット(.mymesh)の場合のみロードを許可
    if (filepath.ends_with(".mymesh"))
    {
        if (!LoadMyMesh(device, filepath)) return false;
    }
    else
    {
        return false;
    }

    return true;
}

bool Model::LoadMyMesh(ID3D11Device* device, const std::string& filepath)
{
    // バイナリモードで一括読み込み
    std::ifstream file(filepath, std::ios::in | std::ios::binary);
    if (!file.is_open()) return false;

    uint32_t vertexCount = 0, indexCount = 0, materialCount = 0, subsetCount = 0;
    file.read(reinterpret_cast<char*>(&vertexCount), sizeof(uint32_t));
    file.read(reinterpret_cast<char*>(&indexCount), sizeof(uint32_t));
    file.read(reinterpret_cast<char*>(&materialCount), sizeof(uint32_t));
    file.read(reinterpret_cast<char*>(&subsetCount), sizeof(uint32_t));
    if (!file) return false;

    // マテリアル（テクスチャパス）のデシリアライズ
    std::vector<std::string> texturePaths(materialCount);
    for (uint32_t i = 0; i < materialCount; i++) {
        uint32_t len = 0;
        file.read(reinterpret_cast<char*>(&len), sizeof(uint32_t));
        if (len > 0) {
            std::string path(len, '\0');
            file.read(&path[0], len);
            texturePaths[i] = path;
        }
    }

    // 構造体の配列としてメモリに直接流し込む（シリアライズの高速化）
    std::vector<BinaryMeshSubset> subsets(subsetCount);
    file.read(reinterpret_cast<char*>(subsets.data()), subsetCount * sizeof(BinaryMeshSubset));

    std::vector<MyEngine::Vertex> vertices(vertexCount);
    file.read(reinterpret_cast<char*>(vertices.data()), vertexCount * sizeof(MyEngine::Vertex));

    std::vector<uint32_t> indices(indexCount);
    file.read(reinterpret_cast<char*>(indices.data()), indexCount * sizeof(uint32_t));

    // 途中でファイルが終わっていたら、壊れたデータをGPUへ送らない
    if (!file) return false;
    file.close();

    // モデル全体の頂点・インデックスバッファを1つだけ作成し、全サブセットで使い回す
    Microsoft::WRL::ComPtr<ID3D11Buffer> sharedVB;
    Microsoft::WRL::ComPtr<ID3D11Buffer> sharedIB;

    D3D11_BUFFER_DESC vbd = { (UINT)(sizeof(MyEngine::Vertex) * vertexCount), D3D11_USAGE_DEFAULT, D3D11_BIND_VERTEX_BUFFER, 0, 0, 0 };
    D3D11_SUBRESOURCE_DATA vd = { vertices.data(), 0, 0 };
    if (FAILED(device->CreateBuffer(&vbd, &vd, &sharedVB))) return false;

    D3D11_BUFFER_DESC ibd = { (UINT)(sizeof(uint32_t) * indexCount), D3D11_USAGE_DEFAULT, D3D11_BIND_INDEX_BUFFER, 0, 0, 0 };
    D3D11_SUBRESOURCE_DATA id = { indices.data(), 0, 0 };
    if (FAILED(device->CreateBuffer(&ibd, &id, &sharedIB))) return false;

    // テクスチャの非同期風事前ロード
    std::vector<Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>> loadedSRVs(materialCount);
    for (uint32_t i = 0; i < materialCount; i++)
    {
        if (!texturePaths[i].empty())
        {
            std::string texPathStr = "Asset/Model/Texture/" + texturePaths[i];
            std::wstring wTexPath(texPathStr.begin(), texPathStr.end());

            HRESULT hr = DirectX::CreateWICTextureFromFile(device, wTexPath.c_str(), nullptr, &loadedSRVs[i]);
            if (FAILED(hr))
            {
                std::cout << "[Model Error] Failed to load texture: " << texPathStr << std::endl;
            }
        }
    }

    // 描画単位（Mesh構造体）への切り分け
    for (uint32_t i = 0; i < subsetCount; i++)
    {
        Mesh mesh;

        // ComPtr同士の代入で参照カウントは自動で1増える
        mesh.vertexBuffer = sharedVB;
        mesh.indexBuffer = sharedIB;

        mesh.startIndex = subsets[i].indexStart;
        mesh.indexCount = subsets[i].indexCount;

        // テクスチャの割り当て（読み込み失敗時は白テクスチャをフォールバックとして使用）
        uint32_t matIdx = subsets[i].materialIndex;
        if (matIdx < materialCount && loadedSRVs[matIdx]) {
            mesh.textureSRV = loadedSRVs[matIdx];
        }
        else {
            mesh.textureSRV = m_pWhiteTextureSRV;
        }

        m_meshes.push_back(mesh);
    }
    return true;
}

bool Model::CreateWhiteTexture(ID3D11Device* device)
{
    if (m_pWhiteTextureSRV) return true; // 既に生成済みならスキップ（シングルトン的挙動）

    // 1x1ピクセルの純白テクスチャを動的に生成する
    D3D11_TEXTURE2D_DESC texDesc = {};
    texDesc.Width = texDesc.Height = texDesc.MipLevels = texDesc.ArraySize = 1;
    texDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    texDesc.SampleDesc.Count = 1;
    texDesc.Usage = D3D11_USAGE_IMMUTABLE;
    texDesc.BindFlags = D3D11_BIND_SHADER_RESOURCE;

    UINT whitePixel = 0xffffffff; // RGBAすべて最大値（純白）
    D3D11_SUBRESOURCE_DATA initData = { &whitePixel, sizeof(UINT), 0 };

    Microsoft::WRL::ComPtr<ID3D11Texture2D> tex;
    HRESULT hr = device->CreateTexture2D(&texDesc, &initData, tex.GetAddressOf());
    if (FAILED(hr)) return false;

    hr = device->CreateShaderResourceView(tex.Get(), nullptr, m_pWhiteTextureSRV.GetAddressOf());
    return SUCCEEDED(hr);
}

Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> Model::LoadSRV(ID3D11Device* device, const std::string& path)
{
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> srv;
    std::wstring wpath = std::wstring(path.begin(), path.end());
    HRESULT hr = DirectX::CreateWICTextureFromFile(device, wpath.c_str(), nullptr, srv.GetAddressOf());
    return SUCCEEDED(hr) ? srv : nullptr;
}

bool Model::CreatePlane(ID3D11Device* device, const std::string& texturePath)
{
    // 作り直した時に前回のメッシュが残って重ね描きされないよう、先に捨てる
    ClearMeshes();

    if (!SetupCommonResources(device)) return false;
    CreateWhiteTexture(device);

    // XZ平面（地面）に対する2x2の基本四角形ポリゴン
    std::vector<MyEngine::Vertex> vertices = {
        // Position(x,y,z)       Normal(x,y,z)    UV(u,v)
        { {-1.0f, 0.0f,  1.0f},  {0, 1, 0},       {0.0f, 0.0f} }, // 左奥
        { { 1.0f, 0.0f,  1.0f},  {0, 1, 0},       {1.0f, 0.0f} }, // 右奥
        { {-1.0f, 0.0f, -1.0f},  {0, 1, 0},       {0.0f, 1.0f} }, // 左手前
        { { 1.0f, 0.0f, -1.0f},  {0, 1, 0},       {1.0f, 1.0f} }, // 右手前
    };

    // 時計回りで2つの三角形を構築
    std::vector<unsigned int> indices = { 0, 1, 2, 2, 1, 3 };

    Mesh mesh;
    mesh.indexCount = (UINT)indices.size();

    D3D11_BUFFER_DESC vbd = { (UINT)(sizeof(MyEngine::Vertex) * vertices.size()), D3D11_USAGE_DEFAULT, D3D11_BIND_VERTEX_BUFFER, 0, 0, 0 };
    D3D11_SUBRESOURCE_DATA vd = { vertices.data(), 0, 0 };
    if (FAILED(device->CreateBuffer(&vbd, &vd, mesh.vertexBuffer.GetAddressOf()))) return false;

    D3D11_BUFFER_DESC ibd = { (UINT)(sizeof(unsigned int) * indices.size()), D3D11_USAGE_DEFAULT, D3D11_BIND_INDEX_BUFFER, 0, 0, 0 };
    D3D11_SUBRESOURCE_DATA id = { indices.data(), 0, 0 };
    if (FAILED(device->CreateBuffer(&ibd, &id, mesh.indexBuffer.GetAddressOf()))) return false;

    if (!texturePath.empty()) {
        mesh.textureSRV = LoadSRV(device, texturePath);
    }
    if (!mesh.textureSRV) {
        mesh.textureSRV = m_pWhiteTextureSRV;
    }

    m_meshes.push_back(mesh);
    return true;
}

void Model::Draw(ID3D11DeviceContext* context, DirectX::XMMATRIX world, DirectX::XMMATRIX view, DirectX::XMMATRIX proj, DirectX::XMFLOAT2 uvScale, float alpha)
{
    if (!m_pConstantBuffer || m_meshes.empty()) return;

    // CPU側で定数バッファ用の構造体を構築
    ConstantBuffer cb;
    cb.World = DirectX::XMMatrixTranspose(world);
    cb.View = DirectX::XMMatrixTranspose(view);
    cb.Projection = DirectX::XMMatrixTranspose(proj);
    cb.UVScale = { uvScale.x, uvScale.y, alpha, 1.0f }; // W成分はアライメントパディング用

    // GPUへデータを転送
    context->UpdateSubresource(m_pConstantBuffer.Get(), 0, nullptr, &cb, 0, 0);

    // アルファ値に応じたブレンドステートの動的切り替え（半透明表現用）
    if (alpha < 1.0f && m_pBlendState) {
        float blendFactor[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
        context->OMSetBlendState(m_pBlendState.Get(), blendFactor, 0xffffffff);
    }
    else {
        context->OMSetBlendState(nullptr, nullptr, 0xffffffff);
    }

    // --- 描画パイプラインの共通設定（ループ外で設定しステート変更の負荷を減らす） ---
    context->IASetInputLayout(m_pInputLayout.Get());
    context->VSSetShader(m_pVertexShader.Get(), nullptr, 0);
    context->PSSetShader(m_pPixelShader.Get(), nullptr, 0);

    ID3D11Buffer* pCB = m_pConstantBuffer.Get();
    context->VSSetConstantBuffers(0, 1, &pCB);

    ID3D11SamplerState* pSS = m_pSamplerState.Get();
    context->PSSetSamplers(0, 1, &pSS);

    // サブセットごとの描画命令発行
    for (auto& mesh : m_meshes)
    {
        UINT stride = sizeof(MyEngine::Vertex), offset = 0;
        ID3D11Buffer* pVB = mesh.vertexBuffer.Get();

        context->IASetVertexBuffers(0, 1, &pVB, &stride, &offset);
        context->IASetIndexBuffer(mesh.indexBuffer.Get(), DXGI_FORMAT_R32_UINT, 0);
        context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

        ID3D11ShaderResourceView* pSRV = mesh.textureSRV.Get();
        context->PSSetShaderResources(0, 1, &pSRV);

        // startIndexを使用することで、1つの大きなバッファ内の特定領域だけを描画する
        context->DrawIndexed(mesh.indexCount, mesh.startIndex, 0);
    }
}

void Model::UpdateConstantBuffer(ID3D11DeviceContext* context, DirectX::XMMATRIX world, DirectX::XMMATRIX view, DirectX::XMMATRIX proj)
{
    ConstantBuffer cb;
    cb.World = DirectX::XMMatrixTranspose(world);
    cb.View = DirectX::XMMatrixTranspose(view);
    cb.Projection = DirectX::XMMatrixTranspose(proj);
    cb.UVScale = { 1.0f, 1.0f, 1.0f, 1.0f };

    context->UpdateSubresource(m_pConstantBuffer.Get(), 0, nullptr, &cb, 0, 0);

    ID3D11Buffer* pCB = m_pConstantBuffer.Get();
    context->VSSetConstantBuffers(0, 1, &pCB);
}

HRESULT Model::LoadShader(ID3D11Device* device)
{
    HRESULT hr;
    Microsoft::WRL::ComPtr<ID3DBlob> pVSBlob;
    Microsoft::WRL::ComPtr<ID3DBlob> pPSBlob;

    // 事前コンパイル済みシェーダー(.cso)の読み込み
    hr = D3DReadFileToBlob(L"Asset/Shader/VertexShader.cso", pVSBlob.GetAddressOf());
    if (FAILED(hr)) {
        std::cout << "[Model Error] Failed to load VertexShader.cso" << std::endl;
        return hr;
    }

    hr = device->CreateVertexShader(pVSBlob->GetBufferPointer(), pVSBlob->GetBufferSize(), nullptr, m_pVertexShader.GetAddressOf());
    if (FAILED(hr)) return hr;

    // 頂点シェーダーへ送るデータのレイアウト定義
    // MyEngine::Vertex 構造体のバイトサイズ（オフセット）と厳密に一致させる必要がある
    D3D11_INPUT_ELEMENT_DESC layout[] =
    {
        { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0,  D3D11_INPUT_PER_VERTEX_DATA, 0 }, // 12バイト(float*3)
        { "NORMAL",   0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0 }, // 12バイト(float*3)
        { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT,    0, 24, D3D11_INPUT_PER_VERTEX_DATA, 0 }, //  8バイト(float*2)
    };

    hr = device->CreateInputLayout(layout, ARRAYSIZE(layout), pVSBlob->GetBufferPointer(), pVSBlob->GetBufferSize(), m_pInputLayout.GetAddressOf());
    if (FAILED(hr)) return hr;

    hr = D3DReadFileToBlob(L"Asset/Shader/PixelShader.cso", pPSBlob.GetAddressOf());
    if (FAILED(hr)) {
        std::cout << "[Model Error] Failed to load PixelShader.cso" << std::endl;
        return hr;
    }

    hr = device->CreatePixelShader(pPSBlob->GetBufferPointer(), pPSBlob->GetBufferSize(), nullptr, m_pPixelShader.GetAddressOf());
    return hr;
}

bool Model::CreateFromDynamicMesh(ID3D11Device* device, const std::vector<RoadVertex>& vertices, const std::vector<UINT>& indices, const std::string& texturePath)
{
    ClearMeshes(); // 再生成時、前回のGPUリソース（VRAM）を解放する

    if (vertices.empty() || indices.empty()) return false;
    if (!SetupCommonResources(device)) return false;
    CreateWhiteTexture(device);

    // 外部から渡された専用の頂点構造体(RoadVertex)を、描画用の汎用構造体に変換
    std::vector<MyEngine::Vertex> myVertices(vertices.size());
    for (size_t i = 0; i < vertices.size(); ++i) {
        myVertices[i].pos = vertices[i].pos;
        myVertices[i].normal = vertices[i].normal;
        myVertices[i].uv = vertices[i].uv;
    }

    Mesh mesh;
    mesh.indexCount = (UINT)indices.size();

    D3D11_BUFFER_DESC vbd = { (UINT)(sizeof(MyEngine::Vertex) * myVertices.size()), D3D11_USAGE_DEFAULT, D3D11_BIND_VERTEX_BUFFER, 0, 0, 0 };
    D3D11_SUBRESOURCE_DATA vd = { myVertices.data(), 0, 0 };
    device->CreateBuffer(&vbd, &vd, mesh.vertexBuffer.GetAddressOf());

    D3D11_BUFFER_DESC ibd = { (UINT)(sizeof(UINT) * indices.size()), D3D11_USAGE_DEFAULT, D3D11_BIND_INDEX_BUFFER, 0, 0, 0 };
    D3D11_SUBRESOURCE_DATA id = { indices.data(), 0, 0 };
    device->CreateBuffer(&ibd, &id, mesh.indexBuffer.GetAddressOf());

    if (!texturePath.empty()) {
        mesh.textureSRV = LoadSRV(device, texturePath);
    }
    if (!mesh.textureSRV) {
        mesh.textureSRV = m_pWhiteTextureSRV;
    }

    m_meshes.push_back(mesh);
    return true;
}

void Model::ClearMeshes()
{
    // std::vectorのclear()により、ComPtrのデストラクタが呼ばれ
    // 自動的にGPUメモリ(ID3D11Buffer等)の解放（Release）が行われる
    m_meshes.clear();
}