#include "Engine/Graphics/Model/Model.h"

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

// ファイルの並びと、そのまま流し込む構造体の大きさが一致していることをビルド時に確かめる
// （パケットの static_assert と同じ考え方。ずれたら読み込みではなくビルドで気づける）
static_assert(sizeof(BinaryMeshSubset) == 12, "BinaryMeshSubset must match the .mymesh layout.");
static_assert(sizeof(MyEngine::Vertex) == 32, "MyEngine::Vertex must match the .mymesh layout.");

namespace
{
    constexpr UINT MAX_ANISOTROPY = 8;                ///< 異方性フィルタの強さ（浅い角度で見る道路をぼやけさせない）
    constexpr uint32_t MAX_TEXTURE_PATH_LENGTH = 260; ///< テクスチャのパスとして受け付ける最大の長さ

    /**
     * @brief 読めないメッシュファイルだった理由をログに出す
     * @param filepath ファイル
     * @param reason 理由
     * @return 常に false（そのまま return できるように）
     */
    bool RejectMesh(const std::string& filepath, const char* reason)
    {
        std::cout << "[Model Error] Invalid mesh file: " << filepath << " (" << reason << ")" << std::endl;
        return false;
    }

    /**
     * @brief UTF-8 の文字列を、Windows の関数に渡せるワイド文字にする
     * @details 1文字ずつ広げるだけだと、日本語を含むパスが壊れるため
     * @param text UTF-8 の文字列
     * @return ワイド文字の文字列（変換できなければ空）
     */
    std::wstring ToWide(const std::string& text)
    {
        const int size = MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, nullptr, 0);
        if (size <= 1) return {};

        std::wstring result(static_cast<size_t>(size - 1), L'\0');
        MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, result.data(), size);
        return result;
    }
}

bool Model::SetupCommonResources(ID3D11Device* device)
{
    // 定数バッファの作成（CPUからGPUへ行列等のデータを送るための窓口）
    D3D11_BUFFER_DESC cbd = { sizeof(ConstantBuffer), D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER, 0, 0, 0 };
    if (FAILED(device->CreateBuffer(&cbd, nullptr, &m_pConstantBuffer))) return false;

    // サンプラーステートの作成
    D3D11_SAMPLER_DESC sampDesc = {};
    sampDesc.Filter = D3D11_FILTER_ANISOTROPIC;
    sampDesc.MaxAnisotropy = MAX_ANISOTROPY;
    sampDesc.AddressU = sampDesc.AddressV = sampDesc.AddressW = D3D11_TEXTURE_ADDRESS_WRAP; // UVが1.0を超えたらリピート
    sampDesc.ComparisonFunc = D3D11_COMPARISON_NEVER;
    sampDesc.MinLOD = 0.0f;
    sampDesc.MaxLOD = D3D11_FLOAT32_MAX;
    if (FAILED(device->CreateSamplerState(&sampDesc, &m_pSamplerState))) return false;

    // アルファブレンド用のステート作成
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
    // バイナリモードで開き、最初にファイル全体の大きさを知っておく
    std::ifstream file(filepath, std::ios::in | std::ios::binary | std::ios::ate);
    if (!file.is_open()) return false;

    const std::streamoff fileSize = file.tellg();
    if (fileSize <= 0) return RejectMesh(filepath, "empty file");
    file.seekg(0, std::ios::beg);

    // ファイルの残りを数えながら読む
    uint64_t remaining = static_cast<uint64_t>(fileSize);
    const auto readBytes = [&file, &remaining](void* dest, uint64_t size) -> bool
        {
            if (size > remaining) return false;
            if (size > 0) file.read(static_cast<char*>(dest), static_cast<std::streamsize>(size));
            if (!file) return false;
            remaining -= size;
            return true;
        };

    // --- 数 ---
    uint32_t vertexCount = 0, indexCount = 0, materialCount = 0, subsetCount = 0;
    if (!readBytes(&vertexCount, sizeof(vertexCount)) || !readBytes(&indexCount, sizeof(indexCount)) ||
        !readBytes(&materialCount, sizeof(materialCount)) || !readBytes(&subsetCount, sizeof(subsetCount)))
    {
        return RejectMesh(filepath, "header is truncated");
    }
    if (vertexCount == 0 || indexCount == 0 || subsetCount == 0) return RejectMesh(filepath, "mesh is empty");

    // --- 材質 ---
    if (static_cast<uint64_t>(materialCount) * sizeof(uint32_t) > remaining)
    {
        return RejectMesh(filepath, "too many materials");
    }

    std::vector<std::string> texturePaths(materialCount);
    for (uint32_t i = 0; i < materialCount; i++)
    {
        uint32_t len = 0;
        if (!readBytes(&len, sizeof(len))) return RejectMesh(filepath, "material is truncated");
        if (len > MAX_TEXTURE_PATH_LENGTH) return RejectMesh(filepath, "texture path is too long");

        texturePaths[i].resize(len);
        if (!readBytes(texturePaths[i].data(), len)) return RejectMesh(filepath, "texture path is truncated");
    }

    // --- 区切り・頂点・インデックス ---
    const uint64_t subsetBytes = static_cast<uint64_t>(subsetCount) * sizeof(BinaryMeshSubset);
    const uint64_t vertexBytes = static_cast<uint64_t>(vertexCount) * sizeof(MyEngine::Vertex);
    const uint64_t indexBytes = static_cast<uint64_t>(indexCount) * sizeof(uint32_t);
    if (subsetBytes + vertexBytes + indexBytes != remaining)
    {
        return RejectMesh(filepath, "file size does not match the counts");
    }

    std::vector<BinaryMeshSubset> subsets(subsetCount);
    std::vector<MyEngine::Vertex> vertices(vertexCount);
    std::vector<uint32_t> indices(indexCount);
    if (!readBytes(subsets.data(), subsetBytes) || !readBytes(vertices.data(), vertexBytes) ||
        !readBytes(indices.data(), indexBytes))
    {
        return RejectMesh(filepath, "failed to read mesh data");
    }
    file.close();

    // --- 中身の範囲 ---
    for (const BinaryMeshSubset& subset : subsets)
    {
        if (static_cast<uint64_t>(subset.indexStart) + subset.indexCount > indexCount)
        {
            return RejectMesh(filepath, "subset is out of the index range");
        }
    }
    for (const uint32_t index : indices)
    {
        if (index >= vertexCount) return RejectMesh(filepath, "index is out of the vertex range");
    }

    // モデル全体の頂点・インデックスバッファを1つだけ作成し、全サブセットで使い回す
    Microsoft::WRL::ComPtr<ID3D11Buffer> sharedVB;
    Microsoft::WRL::ComPtr<ID3D11Buffer> sharedIB;

    D3D11_BUFFER_DESC vbd = { (UINT)(sizeof(MyEngine::Vertex) * vertexCount), D3D11_USAGE_DEFAULT, D3D11_BIND_VERTEX_BUFFER, 0, 0, 0 };
    D3D11_SUBRESOURCE_DATA vd = { vertices.data(), 0, 0 };
    if (FAILED(device->CreateBuffer(&vbd, &vd, &sharedVB))) return false;

    D3D11_BUFFER_DESC ibd = { (UINT)(sizeof(uint32_t) * indexCount), D3D11_USAGE_DEFAULT, D3D11_BIND_INDEX_BUFFER, 0, 0, 0 };
    D3D11_SUBRESOURCE_DATA id = { indices.data(), 0, 0 };
    if (FAILED(device->CreateBuffer(&ibd, &id, &sharedIB))) return false;

    // テクスチャを読む（ミップマップつき。読めなかった材質は下で白テクスチャにする）
    std::vector<Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>> loadedSRVs(materialCount);
    for (uint32_t i = 0; i < materialCount; i++)
    {
        if (!texturePaths[i].empty())
        {
            loadedSRVs[i] = LoadSRV(device, "Asset/Model/Texture/" + texturePaths[i]);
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
    // 遠くで模様がちらつかないよう、縮小した画像（ミップマップ）も一緒に作る
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> context;
    device->GetImmediateContext(context.GetAddressOf());

    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> srv;
    const HRESULT hr = DirectX::CreateWICTextureFromFile(
        device, context.Get(), ToWide(path).c_str(), nullptr, srv.GetAddressOf());
    if (FAILED(hr))
    {
        std::cout << "[Model Error] Failed to load texture: " << path << std::endl;
        return nullptr;
    }
    return srv;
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
    hr = D3DReadFileToBlob(L"Asset/Shader/VS_Model.cso", pVSBlob.GetAddressOf());
    if (FAILED(hr)) {
        std::cout << "[Model Error] Failed to load VS_Model.cso" << std::endl;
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

    hr = D3DReadFileToBlob(L"Asset/Shader/PS_Model.cso", pPSBlob.GetAddressOf());
    if (FAILED(hr)) {
        std::cout << "[Model Error] Failed to load PS_Model.cso" << std::endl;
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