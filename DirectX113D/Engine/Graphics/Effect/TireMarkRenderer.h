/**
 * @file TireMarkRenderer.h
 * @brief 地面に残ったタイヤ痕を溜めて、まとめて描くシングルトン
 * @details
 * 固定長の輪（リングバッファ）に溜め、いっぱいになったら一番古い痕から上書きする（走っている間にメモリを確保しない）。
 * 全部の痕を1本の動的頂点バッファに書き出し、ドローコール1回で描く。
 * シェーダーはパーティクルと同じもの（位置・UV・色）を使う。どこに痕を付けるかは知らない。
 */
#pragma once
#include "Engine/Graphics/Effect/TireMarkSegment.h"

#include <d3d11.h>
#include <DirectXMath.h>
#include <wrl/client.h>
#include <vector>

class TireMarkRenderer
{
public:
    static constexpr int MAX_SEGMENTS = 4096; ///< 同時に残せる区切りの数

    /// @brief タイヤ痕の見た目（デバッグUIで調整し、graphics.json に保存する）
    struct Settings
    {
        float opacity = 0.65f; ///< 一番濃い所の不透明度
        float width = 24.0f;   ///< 帯の幅（ワールドの長さ）
        float lifeSec = 15.0f; ///< 消えるまでの時間（秒）
    };

    static TireMarkRenderer& Instance()
    {
        static TireMarkRenderer instance;
        return instance;
    }

    bool Init(ID3D11Device* device);

    /// @brief 区切りを1つ足す（いっぱいなら一番古いものを上書きする）
    void Add(const TireMarkSegment& segment);

    /// @brief 全部の痕の時間を進める
    void Update(float dt) { m_nowSec += dt; }

    /// @brief 全部の痕を消す（シーンの始めに呼ぶ）
    void Clear();

    /// @brief 残っている痕を描く（地面の後、車の前に呼ぶ。車が痕の上に重なるように）
    void Draw(ID3D11DeviceContext* context, const DirectX::XMMATRIX& view, const DirectX::XMMATRIX& proj);

    Settings& GetSettings() { return m_settings; }

    /// @brief 見た目を調整するデバッグUI
    void DrawDebugGUI();

private:
    /// @brief 頂点（パーティクルのシェーダーと同じ並び）
    struct MarkVertex
    {
        DirectX::XMFLOAT3 pos;
        DirectX::XMFLOAT2 uv;
        DirectX::XMFLOAT4 color;
    };

    /// @brief 溜めてある区切り1つ
    struct Mark
    {
        TireMarkSegment segment;
        float bornSec = 0.0f; ///< 付いた時刻
    };

    std::vector<Mark> m_marks; ///< 輪として使う（大きさは最初に MAX_SEGMENTS に決め、変えない）
    int m_nextIndex = 0;       ///< 次に書き込む場所
    int m_count = 0;           ///< 書き込まれている数
    float m_nowSec = 0.0f;     ///< 最後に Clear してからの時間
    Settings m_settings;

    Microsoft::WRL::ComPtr<ID3D11Buffer> m_pVertexBuffer;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_pIndexBuffer;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_pConstantBuffer;
    Microsoft::WRL::ComPtr<ID3D11VertexShader> m_pVertexShader;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> m_pPixelShader;
    Microsoft::WRL::ComPtr<ID3D11InputLayout> m_pInputLayout;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_pTextureSRV;
    Microsoft::WRL::ComPtr<ID3D11SamplerState> m_pSampler;
    Microsoft::WRL::ComPtr<ID3D11BlendState> m_pBlendState;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilState> m_pDepthState;
    Microsoft::WRL::ComPtr<ID3D11RasterizerState> m_pRasterizerState;

    TireMarkRenderer() : m_marks(MAX_SEGMENTS) {}
    ~TireMarkRenderer() = default;
    TireMarkRenderer(const TireMarkRenderer&) = delete;
    TireMarkRenderer& operator=(const TireMarkRenderer&) = delete;

    /// @brief 帯の断面のテクスチャを作る（真ん中が濃く、両端が透明）
    bool CreateBandTexture(ID3D11Device* device);
};
