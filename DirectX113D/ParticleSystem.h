/**
 * @file ParticleSystem.h
 * @brief ビルボードパーティクルの生成・更新・描画を一括で行うシングルトン
 * @details
 * 実行中の動的確保を避けるため、固定長のプールから使い回します。
 * 全パーティクルを1本の動的頂点バッファへ毎フレーム書き出し、
 * ドローコール1回でまとめて描画します。
 */
#pragma once
#include <d3d11.h>
#include <DirectXMath.h>
#include <wrl/client.h>
#include <array>

class ParticleSystem
{
public:
    // 同時に存在できるパーティクルの上限
    static constexpr int MAX_PARTICLES = 512;

private:
    /**
     * @struct Particle
     * @brief パーティクル1つ分の状態
     */
    struct Particle
    {
        DirectX::XMFLOAT3 pos = {};
        DirectX::XMFLOAT3 velocity = {};
        DirectX::XMFLOAT4 color = {};
        float life = 0.0f;      ///< 残り寿命（秒）。0以下で消滅
        float lifeMax = 1.0f;
        float startSize = 0.0f;
        float endSize = 0.0f;
        bool  active = false;
    };

    /**
     * @struct ParticleVertex
     * @brief ビルボード1頂点分のデータ
     */
    struct ParticleVertex
    {
        DirectX::XMFLOAT3 pos;
        DirectX::XMFLOAT2 uv;
        DirectX::XMFLOAT4 color;
    };

    std::array<Particle, MAX_PARTICLES> m_particles;
    int m_searchStart = 0; ///< 空きスロット探索の開始位置（毎回先頭から探さないため）

    Microsoft::WRL::ComPtr<ID3D11Buffer> m_pVertexBuffer;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_pIndexBuffer;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_pConstantBuffer;
    Microsoft::WRL::ComPtr<ID3D11VertexShader> m_pVertexShader;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> m_pPixelShader;
    Microsoft::WRL::ComPtr<ID3D11InputLayout> m_pInputLayout;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_pTextureSRV;
    Microsoft::WRL::ComPtr<ID3D11SamplerState> m_pSampler;
    Microsoft::WRL::ComPtr<ID3D11BlendState> m_pBlendState;

    // 半透明のパーティクル同士が深度で消し合わないよう、深度書き込みだけを止める
    Microsoft::WRL::ComPtr<ID3D11DepthStencilState> m_pDepthState;

    ParticleSystem() = default;
    ~ParticleSystem() = default;
    ParticleSystem(const ParticleSystem&) = delete;
    ParticleSystem& operator=(const ParticleSystem&) = delete;

    /**
     * @brief 煙用のテクスチャをコード上で生成する
     * @details 中心が濃く外周が透明な円。外部アセットに依存させないための処理です。
     */
    bool CreateSmokeTexture(ID3D11Device* device);

    /**
     * @brief 空いているパーティクルスロットを1つ確保する
     * @return 見つからなければ nullptr（上限に達している）
     */
    Particle* Allocate();

public:
    static ParticleSystem& Instance()
    {
        static ParticleSystem instance;
        return instance;
    }

    bool Init(ID3D11Device* device);

    /**
     * @brief 全パーティクルの寿命と位置を進める
     */
    void Update(float dt);

    /**
     * @brief 生存中のパーティクルをカメラに正対させて一括描画する
     */
    void Draw(ID3D11DeviceContext* context, const DirectX::XMMATRIX& view, const DirectX::XMMATRIX& proj);

    /**
     * @brief 全パーティクルを即座に消す（シーン切り替え時に呼ぶ）
     */
    void Clear();

    /**
     * @brief タイヤのスモークを発生させる
     * @param pos 発生位置（タイヤの接地点付近）
     * @param carVelocity 車の速度。煙を後方へ流すために使う
     * @param intensity 0.0〜1.0。滑りが強いほど濃く大きくなる
     */
    void EmitTireSmoke(const DirectX::XMFLOAT3& pos, const DirectX::XMFLOAT3& carVelocity, float intensity);

    int GetActiveCount() const;
};