/**
 * @file Model.h
 * @brief 3Dモデルデータのロード、保持、およびDirectX11による描画を行うコアクラス
 * @details
 * 独自のバイナリ形式(.mymesh)の読み込み、および動的メッシュ(道・板ポリゴン)の生成に対応します。
 * バッファやシェーダーのリソース管理をComPtrで安全に行います。
 */
#pragma once
#include <d3d11.h>
#include <string>
#include <vector>
#include <DirectXMath.h>
#include <wrl/client.h>

#include "Engine/Graphics/Model/Vertex.h"

 /**
  * @brief 頂点シェーダーへ送る座標変換用の定数バッファ
  */
struct ConstantBuffer
{
    DirectX::XMMATRIX World;
    DirectX::XMMATRIX View;
    DirectX::XMMATRIX Projection;
    DirectX::XMFLOAT4 UVScale; // x,y:スケール, z:アルファ, w:未使用（16バイトアライメント用）
};

class Model
{
public:
    /**
     * @brief マテリアル（テクスチャ）単位で描画を分割するためのメッシュ構造体
     */
    struct Mesh
    {
        Microsoft::WRL::ComPtr<ID3D11Buffer> vertexBuffer;
        Microsoft::WRL::ComPtr<ID3D11Buffer> indexBuffer;
        Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> textureSRV;
        UINT indexCount = 0;
        UINT startIndex = 0;
    };

private:
    std::vector<Mesh> m_meshes;

    // 描画パイプラインステート
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_pConstantBuffer;
    Microsoft::WRL::ComPtr<ID3D11VertexShader> m_pVertexShader;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> m_pPixelShader;
    Microsoft::WRL::ComPtr<ID3D11InputLayout> m_pInputLayout;
    Microsoft::WRL::ComPtr<ID3D11SamplerState> m_pSamplerState;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_pWhiteTextureSRV;

    // 半透明合成用ステート
    Microsoft::WRL::ComPtr<ID3D11BlendState> m_pBlendState;

    bool LoadMyMesh(ID3D11Device* device, const std::string& filepath);
    bool CreateWhiteTexture(ID3D11Device* device);
    bool SetupCommonResources(ID3D11Device* device);
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> LoadSRV(ID3D11Device* device, const std::string& path);

public:
    Model() = default;
    ~Model() = default;

    /**
     * @brief ファイルからモデルデータを読み込み初期化する
     */
    bool Init(ID3D11Device* device, const std::string& filepath);

    /**
     * @brief 指定したテクスチャを持つ単純な板（Plane）モデルを動的に生成する
     */
    bool CreatePlane(ID3D11Device* device, const std::string& texturePath);

    /**
     * @brief 動的に生成された頂点リストからメッシュを構築する（道・オイル・アイテム箱など）
     */
    bool CreateFromDynamicMesh(ID3D11Device* device, const std::vector<MyEngine::Vertex>& vertices, const std::vector<UINT>& indices, const std::string& texturePath = "");

    /**
     * @brief モデルを描画する
     * @param context DirectX のデバイスコンテキスト
     * @param world ワールド行列
     * @param view カメラのビュー行列
     * @param proj カメラのプロジェクション行列
     * @param uvScale UVのタイリング（リピート）スケール
     * @param alpha 透明度（1.0未満で自動的に半透明描画ステートに切り替わる）
     */
    void Draw(ID3D11DeviceContext* context, DirectX::XMMATRIX world, DirectX::XMMATRIX view, DirectX::XMMATRIX proj, DirectX::XMFLOAT2 uvScale, float alpha = 1.0f);

    void UpdateConstantBuffer(ID3D11DeviceContext* context, DirectX::XMMATRIX world, DirectX::XMMATRIX view, DirectX::XMMATRIX proj);
    HRESULT LoadShader(ID3D11Device* device);

    /**
     * @brief 再生成時に古いメッシュのメモリを解放する
     */
    void ClearMeshes();
};