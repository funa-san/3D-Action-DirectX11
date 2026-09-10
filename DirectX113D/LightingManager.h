/**
 * @brief シーン全体の光源情報を一元管理し、ピクセルシェーダーへ供給するシングルトン
 * @details
 * 太陽の向き・光の色・環境光を時間帯から算出し、
 * 毎フレーム定数バッファ(b1)としてバインドします。
 * 各モデルが個別に光源を持つとシーン内で矛盾するため、1箇所に集約しています。
 */
#pragma once
#include <d3d11.h>
#include <DirectXMath.h>
#include <wrl/client.h>

 /**
  * @brief PixelShader.hlsl の cbuffer LightBuffer と厳密に一致させる構造体
  * @details
  * HLSLの定数バッファは16バイト単位で区切られるため、
  * float3 の直後に float を置いて隙間なく詰めています。
  * 並びが1つでもズレると、シェーダー側が別の値を読んでしまいます。
  */
struct LightBufferData
{
    DirectX::XMFLOAT3 sunDir;      ///< 面から光源へ向かう正規化ベクトル
    float timeOfDay = 0.0f;        ///< 0.0:昼 ～ 1.0:夜

    DirectX::XMFLOAT3 sunColor;    ///< 直接光の色
    float sunIntensity = 1.0f;     ///< 直接光の強さ

    DirectX::XMFLOAT3 skyColor;    ///< 上方向からの環境光（空の色）
    float specularStrength = 0.0f; ///< スペキュラ（光沢）の強さ

    DirectX::XMFLOAT3 groundColor; ///< 下方向からの環境光（地面の照り返し）
    float padding0 = 0.0f;

    DirectX::XMFLOAT3 cameraPos;   ///< スペキュラ計算に使う視点座標
    float padding1 = 0.0f;
};

// 定数バッファは16バイトの倍数である必要がある
static_assert(sizeof(LightBufferData) % 16 == 0, "LightBufferData must be 16-byte aligned.");

class LightingManager
{
public:
    /**
     * @struct Settings
     * @brief JSONへ保存する調整用パラメータ
     */
    struct Settings
    {
        float timeOfDay = 0.0f;         ///< 0.0:昼 ～ 1.0:夜
        float sunIntensityScale = 1.0f; ///< 直接光の倍率
        float ambientScale = 1.0f;      ///< 環境光の倍率
        float specularStrength = 0.35f; ///< スペキュラの強さ
    };

private:
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_pConstantBuffer;
    LightBufferData m_data = {};

    Settings m_settings;

    float m_timeOfDay = 0.0f;         ///< 0.0:昼 ～ 1.0:夜
    float m_sunIntensityScale = 1.0f; ///< 直接光の倍率（調整用）
    float m_ambientScale = 1.0f;      ///< 環境光の倍率（調整用）
    float m_specularStrength = 0.35f; ///< スペキュラの強さ

    LightingManager() = default;
    ~LightingManager() = default;

    // シングルトンの安全性を担保するためのコピー禁止
    LightingManager(const LightingManager&) = delete;
    LightingManager& operator=(const LightingManager&) = delete;

    /**
     * @brief 時間帯から太陽の向きと各種の色を算出し、m_dataを更新する
     */
    void UpdateFromTimeOfDay();

public:
    static LightingManager& Instance()
    {
        static LightingManager instance;
        return instance;
    }

    /**
     * @brief 定数バッファを生成する（アプリ初期化時に1回）
     */
    bool Init(ID3D11Device* device);

    /**
     * @brief 時間帯を設定する
     * @param t 0.0:昼 ～ 1.0:夜
     */
    void SetTimeOfDay(float t);
    float GetTimeOfDay() const { return m_timeOfDay; }

    /**
    * @brief 保存・読み込みのために調整値へアクセスする
    */
    Settings& GetSettings() { return m_settings; }
    const Settings& GetSettings() const { return m_settings; }

    /**
     * @brief 視点座標を設定する（スペキュラの計算に必要）
     * @details 各シーンのUpdateでカメラ位置を渡します。
     */
    void SetCameraPos(const DirectX::XMFLOAT3& pos) { m_data.cameraPos = pos; }

    /**
     * @brief 定数バッファを更新し、ピクセルシェーダーのスロット b1 へバインドする
     * @details 3Dモデルを描画する前に、毎フレーム1回だけ呼びます。
     */
    void Apply(ID3D11DeviceContext* context);

    /**
     * @brief 光源を実行中に調整するためのデバッグUI
     */
    void DrawDebugGUI();
};