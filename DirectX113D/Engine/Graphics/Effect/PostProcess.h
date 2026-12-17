/**
 * @file PostProcess.h
 * @brief 全画面のポストプロセス（ブルーム・トーンマップ・色調補正）を行うクラス
 * @details
 * オフスクリーンに描いたHDRのシーンを受け取り、
 * 「輝度抽出 → ぼかし → 合成」の多段パスを経て最終的な絵を作ります。
 * ぼかしは1/4解像度で行うことで、負荷を約1/16に抑えています。
 */
#pragma once
#include <d3d11.h>
#include <DirectXMath.h>
#include <wrl/client.h>
#include <chrono>

#include "Engine/Graphics/ScreenLayout.h"

class PostProcess
{
public:
    /**
     * @struct Settings
     * @brief 実行中に調整するポストプロセスのパラメータ
     */
    struct Settings
    {
        bool  enabled = true;              ///< falseならシーンを素通しする（比較用）
        float bloomThreshold = 0.80f;      ///< この明るさを超えた部分が光る
        float bloomKnee = 0.30f;           ///< しきい値付近のなだらかさ
        float bloomIntensity = 0.55f;      ///< ブルームの強さ
        float bloomStretch = 2.0f;         ///< 横方向のぼかし倍率（光が横へ伸びる）
        float exposure = 1.15f;            ///< 露出
        float saturation = 1.12f;          ///< 彩度
        float contrast = 1.05f;            ///< コントラスト
        float speedBlurScale = 1.0f;       ///< 速度連動ラジアルブラーの最大量
        float blurInnerRadius = 0.35f;     ///< この半径の内側は効果を掛けない（中央を鮮明に保つ）
        float blurOuterRadius = 1.0f;      ///< この半径でブラーが最大になる（内側との差が大きいほど境目がなだらか。1で画面の隅）
        float chromaticAberration = 0.40f; ///< 色収差の強さ（0で無効）
        float gradeStrength = 0.20f;       ///< カラーグレードの適用量（0で無効）

        // ---- 加速時（速度で効かせ方を変える）----
        float speedBlurStart = 0.0f;       ///< この速さ（最高速に対する割合）からブラーと色収差を効かせ始める
        float speedBlurCurve = 1.0f;       ///< 効き始めから最高速までの立ち上がり（1で一定、大きいほど速い所で急に強くなる）

        // ---- ダッシュ（アイテム）中に足す ----
        float boostBlur = 0.0f;            ///< ダッシュ中に足す放射ブラー
        float boostChromatic = 0.0f;       ///< ダッシュ中に足す色収差

        // ---- 加速線（外側から中心へ向かう細い線）----
        float speedLineStrength = 0.12f;   ///< 最高速の時の加速線の濃さ（ブラーと同じ「効き始める速さ・カーブ」に従う。0で出ない）
        float boostSpeedLines = 0.20f;     ///< ダッシュ中に足す加速線の濃さ
        float speedLineDensity = 0.30f;    ///< 加速線の数の割合（0〜1。1で72本すべて）
    };

private:
    /**
     * @struct ScratchTarget
     * @brief ブルームの中間結果を貯めるための、深度を持たない軽量な描画先
     */
    struct ScratchTarget
    {
        Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
        Microsoft::WRL::ComPtr<ID3D11RenderTargetView> rtv;
        Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> srv;

        bool Create(ID3D11Device* device, UINT width, UINT height);
    };

    /**
     * @struct PostProcessBufferData
     * @brief 各シェーダーの cbuffer と一致させる構造体
     */
    struct PostProcessBufferData
    {
        DirectX::XMFLOAT2 blurDirection = { 0.0f, 0.0f };
        float bloomThreshold = 0.0f;
        float bloomKnee = 0.0f;

        float bloomIntensity = 0.0f;
        float exposure = 0.0f;
        float saturation = 0.0f;
        float contrast = 0.0f;

        float speedBlur = 0.0f;
        float chromaticAberration = 0.0f;
        float gradeStrength = 0.0f;
        float blurInnerRadius = 0.0f;

        float blurOuterRadius = 1.0f;
        float speedLines = 0.0f;
        float speedLineDensity = 0.0f;
        float time = 0.0f;
    };

    static_assert(sizeof(PostProcessBufferData) % 16 == 0, "PostProcessBufferData must be 16-byte aligned.");

    UINT m_bloomWidth = 0;
    UINT m_bloomHeight = 0;

    Microsoft::WRL::ComPtr<ID3D11VertexShader> m_pFullScreenVS;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> m_pCopyPS;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> m_pBloomExtractPS;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> m_pBloomBlurPS;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> m_pCompositePS;

    Microsoft::WRL::ComPtr<ID3D11SamplerState> m_pSampler;
    Microsoft::WRL::ComPtr<ID3D11RasterizerState> m_pRasterizerState;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_pConstantBuffer;

    // ブルームのぼかしに使うピンポン用バッファ
    ScratchTarget m_bloomA;
    ScratchTarget m_bloomB;

    Settings m_settings;

    // 加速線を出し直すための時計（Init した時から数える）
    std::chrono::steady_clock::time_point m_startTime = std::chrono::steady_clock::now();

    // シーンが毎フレーム設定する速度（0.0:停止 ～ 1.0:最高速）
    // フレーム先頭で0に戻るため、設定しないシーンでは自動的に無効になる
    float m_speedNormalized = 0.0f;

    // シーンが毎フレーム設定するダッシュの効き（0.0:なし ～ 1.0:ダッシュ中）。速度と同じくフレーム先頭で0に戻る
    float m_boostAmount = 0.0f;

    // ImGuiのプレビュー用。こちらは毎フレームのリセット対象にしない
    float m_debugSpeedOverride = 0.0f;
    float m_debugBoostOverride = 0.0f;

    /**
     * @brief 全画面三角形を1回描画する（1パス分）
     * @details ビューポートを引数で受けることで、最終出力だけ黒帯付きにできる
     */
    void DrawPass(ID3D11DeviceContext* context, ID3D11PixelShader* ps,
        ID3D11RenderTargetView* dest, float x, float y, float width, float height);

    /**
     * @brief 定数バッファを現在の設定で更新する
     */
    void UpdateConstantBuffer(ID3D11DeviceContext* context, const DirectX::XMFLOAT2& blurDirection);

public:
    /**
     * @brief シェーダーと中間バッファを生成する
     * @param device D3D11 デバイス
     * @param width 画面の幅（ブルーム用バッファはこの1/4で作られる）
     * @param height 画面の高さ
     */
    bool Init(ID3D11Device* device, UINT width, UINT height);

    /**
     * @brief シーンにポストプロセスを適用し、指定の描画先へ出力する
     * @param context DirectX のデバイスコンテキスト
     * @param source ポストプロセスを掛けるシーンの絵（内部解像度）
     * @param dest 出力先（バックバッファ）
     * @param layout 内部解像度をどの位置・倍率で出力するか
     */
    void Apply(ID3D11DeviceContext* context, ID3D11ShaderResourceView* source,
        ID3D11RenderTargetView* dest, const ScreenLayout& layout);

    Settings& GetSettings() { return m_settings; }

    /**
     * @brief フレームの先頭で呼び、シーンが設定した速度をリセットする
     * @details
     * 前のシーンが設定した値が残り続けるのを防ぐため、
     * 毎フレーム設定されなければ効果なしという扱いにしています。
     */
    void BeginFrame() { m_speedNormalized = 0.0f; m_boostAmount = 0.0f; }

    /**
     * @brief 速度に応じた演出量を設定する（毎フレーム呼ぶ）
     */
    void SetSpeed(float normalized);

    /**
     * @brief ダッシュ（アイテム）の効きを設定する（毎フレーム呼ぶ）
     * @param amount 0.0（なし）～ 1.0（ダッシュ中）。始まりと終わりはなめらかにした値を渡す
     */
    void SetBoost(float amount);

    /**
     * @brief パラメータを実行中に調整するためのデバッグUI
     */
    void DrawDebugGUI();
};

/**
  * @brief 実行中のPostProcessインスタンスへデバッグUIからアクセスするための窓口
  * @details
  * PostProcessはApplicationが所有しますが、調整UIは各シーンから呼びたいため、
  * 所有権を移さずに参照だけを共有します。
  */
namespace PostProcessAccess
{
    void Register(PostProcess* instance);
    PostProcess* Get();
}