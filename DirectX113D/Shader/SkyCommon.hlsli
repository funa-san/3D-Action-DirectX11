// 空の頂点シェーダーとピクセルシェーダーで共通の定義
// cbuffer は SkyBox.cpp の SkyBoxBufferData と並びを完全に一致させる（ずれると別の値を読む）
#ifndef SKY_COMMON_HLSLI
#define SKY_COMMON_HLSLI

cbuffer SkyBoxBuffer : register(b0)
{
    matrix invViewProj; // 画面の位置 → 視線の向き（ビューの平行移動を外した行列の逆行列）

    float rotation; // パノラマ画像の回転（1 で1周。太陽の向きに合わせる）
    float brightness; // 明るさの倍率（ガンマ空間の色に掛ける値。夜の暗さも含む）
    float exposure; // ポストプロセスの露出
    float toneMapCompensation; // 1: 後段のトーンマップを打ち消す 0: 打ち消さない

    float horizonMinY; // 視線の高さがこれより下なら、この高さの色を使う（画像の下半分は使わない）
    float3 padding;
};

struct SKY_PS_INPUT
{
    float4 Pos : SV_POSITION;
    float2 Ndc : TEXCOORD0; // 画面上の位置（-1〜1）
};

static const float PI = 3.14159265f;

#endif
