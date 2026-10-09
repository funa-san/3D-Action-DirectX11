// 空の頂点シェーダーとピクセルシェーダーで共通の定義
// cbuffer は SkyBox.cpp の SkyBoxBufferData と並びを完全に一致させる（ずれると別の値を読む）
#ifndef SKY_COMMON_HLSLI
#define SKY_COMMON_HLSLI

cbuffer SkyBoxBuffer : register(b0)
{
    matrix wvp;

    float3 sunDir; // 地面から太陽へ向かう向き（3Dモデルの光と同じもの）
    float timeOfDay; // 0:昼 ～ 1:夜

    float brightness; // 空の明るさの倍率
    float haze; // もや（Mie 散乱）の濃さの倍率
    float exposure; // ポストプロセスの露出
    float toneMapCompensation; // 1: 後段のトーンマップを打ち消す 0: 打ち消さない

    float3 cloudOffset; // 雲の模様のずらし量（風で流れる分と「別の雲にする」の分）
    float cloudCoverage; // 雲の量（0 で雲なし）

    float cloudScale; // 雲のノイズの細かさ（1km あたりの目の数。大きいほど雲が小さい）
    float cloudDensity; // 雲の濃さ（1km あたりの光の減り方）
    float2 padding;
};

struct SKY_PS_INPUT
{
    float4 Pos : SV_POSITION;
    float3 WorldPos : TEXCOORD0; // 頂点のローカル座標（＝中心からの方向）
};

static const float PI = 3.14159265f;

#endif