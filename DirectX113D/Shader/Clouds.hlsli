// 生成した雲（ノイズで形を作り、視線に沿って進みながら明るさを積み上げる）
// 長さの単位は km。地球を中心に置いた座標で計算する
#ifndef CLOUDS_HLSLI
#define CLOUDS_HLSLI

#include "Atmosphere.hlsli"

Texture2D g_NoiseTex : register(t0); // 雲のノイズ用の乱数（R は G を (37, 17) ずらした値）
SamplerState g_NoiseSampler : register(s0); // 乱数テクスチャ用（繰り返し・線形補間）

// ---- 雲の定数 ----
static const float CLOUD_BOTTOM = 1.5f; // 雲の層の底の高さ（km）
static const float CLOUD_TOP = 3.5f; // 雲の層のてっぺんの高さ（km）
static const int CLOUD_STEPS = 48; // 雲の層を進む歩数（重ければ 32 に下げる）
static const int CLOUD_LIGHT_STEPS = 5; // 各点から太陽の方へ進む歩数（雲の中の影）
static const float CLOUD_MAX_MARCH = 30.0f; // 雲の層を進む最大の距離（km。地平線方向で歩幅が伸びすぎないように）
static const float CLOUD_FADE_DISTANCE = 25.0f; // 遠い雲を空に溶かす距離の目安（km）
static const float3 CLOUD_AMBIENT = float3(0.15f, 0.19f, 0.27f); // 空から雲に当たる光
static const float NOISE_TEXTURE_SIZE = 256.0f;

/// 雲の見た目の設定（cbuffer の値をまとめて渡す）
struct CloudParams
{
    float coverage; // 雲の量（0 で雲なし）
    float scale; // ノイズの細かさ（1km あたりの目の数）
    float density; // 雲の濃さ（1km あたりの光の減り方）
    float3 offset; // 模様のずらし量
    float haze; // もやの濃さの倍率（雲に当たる日の光の色に使う）
};

/**
 * 3Dの値ノイズ（0〜1）
 * 2Dの乱数テクスチャを z ごとに (37, 17) ずらして読む。R には隣の z の値が入っているので、1回の読み込みで済む
 */
float ValueNoise3D(float3 x)
{
    const float3 p = floor(x);
    float3 f = frac(x);
    f = f * f * (3.0f - 2.0f * f);
    const float2 uv = (p.xy + float2(37.0f, 17.0f) * p.z) + f.xy;
    const float2 rg = g_NoiseTex.SampleLevel(g_NoiseSampler, (uv + 0.5f) / NOISE_TEXTURE_SIZE, 0).yx;
    return lerp(rg.x, rg.y, f.z);
}

/**
 * 細かさを倍々に変えて重ねたノイズ（0〜1）
 * @param octaves 重ねる数（多いほど細かい凹凸が出るが重い）
 */
float Fbm(float3 p, int octaves)
{
    float sum = 0.0f;
    float amplitude = 0.5f;
    float total = 0.0f;

    [loop]
    for (int i = 0; i < octaves; ++i)
    {
        sum += ValueNoise3D(p) * amplitude;
        total += amplitude;
        p *= 2.03f;
        amplitude *= 0.5f;
    }
    return sum / total;
}

/**
 * 雲の濃さ（1km あたりの光の減り方。0 なら雲がない）
 * @param p 地球の中心を原点にした位置（km）
 * @param isForLight 太陽の方へ進む影の計算用か（細かい凹凸を省いて軽くする）
 */
float CloudDensity(float3 p, bool isForLight, CloudParams params)
{
    const float height = length(p) - EARTH_RADIUS;
    const float h01 = (height - CLOUD_BOTTOM) / (CLOUD_TOP - CLOUD_BOTTOM);
    if (h01 <= 0.0f || h01 >= 1.0f)
        return 0.0f;

    // 底は平らに、上は丸く細るように、高さで濃さを絞る（積雲の形）
    const float heightShape = saturate(h01 / 0.12f) * saturate((1.0f - h01) / 0.6f);

    // 大きな形：ノイズのうち「量」を超えた所だけを雲にする（地表からの座標にして小数の精度を保つ）
    const float3 local = float3(p.x, height, p.z);
    const float3 q = local * params.scale + params.offset;
    const float baseNoise = Fbm(q * float3(1.0f, 1.6f, 1.0f), isForLight ? 3 : 4);
    float density = saturate((baseNoise - (1.0f - params.coverage)) / max(params.coverage, 0.01f)) * heightShape;
    if (density <= 0.0f)
        return 0.0f;

    // 縁を細かいノイズで削って、もこもこさせる
    if (!isForLight)
    {
        const float detail = Fbm(q * 6.0f, 2);
        density = saturate(density - (1.0f - density) * detail * 0.45f);
    }
    return density * params.density;
}

/// 光が散る向きの偏り（g が正なら前へ、負なら後ろへ強く散る）
float HenyeyGreenstein(float g, float mu)
{
    const float g2 = g * g;
    return (1.0f - g2) / (4.0f * PI * pow(1.0f + g2 - 2.0f * g * mu, 1.5f));
}

/**
 * 雲の層を視線に沿って進み、雲の明るさ（線形）と、雲の後ろの空が透ける割合を求める
 * @param dir 視線の向き（地平線で止めていない、本当の向き）
 * @param sun 太陽の向き
 * @param jitter 0〜1 の乱数（歩き始めを画素ごとにずらして、横縞を消す）
 * @param params 雲の見た目の設定
 * @param transmittance 雲の後ろの空が透ける割合
 */
float3 MarchClouds(float3 dir, float3 sun, float jitter, CloudParams params, out float transmittance)
{
    transmittance = 1.0f;
    if (params.coverage <= 0.0f || dir.y <= 0.01f)
        return 0.0f;

    const float3 origin = float3(0.0f, EARTH_RADIUS + 0.001f, 0.0f);
    const float start = RayToSphereFar(origin, dir, EARTH_RADIUS + CLOUD_BOTTOM);
    const float end = min(RayToSphereFar(origin, dir, EARTH_RADIUS + CLOUD_TOP), start + CLOUD_MAX_MARCH);
    const float stepLength = (end - start) / CLOUD_STEPS;

    // 前へ強く散る（太陽側で縁が光る）＋少しだけ後ろへも散る
    const float mu = dot(dir, sun);
    const float phase = 0.7f * HenyeyGreenstein(0.8f, mu) + 0.3f * HenyeyGreenstein(-0.2f, mu);
    const float3 sunLight = SUN_INTENSITY * 0.12f * SunTransmittance(sun, CLOUD_BOTTOM, params.haze);

    float T = 1.0f;
    float3 light = 0.0f;

    [loop]
    for (int i = 0; i < CLOUD_STEPS && T > 0.01f; ++i)
    {
        const float3 p = origin + dir * (start + stepLength * (i + jitter));
        const float sigma = CloudDensity(p, false, params);
        if (sigma <= 0.0f)
            continue;

        // 太陽の方へ少しずつ歩幅を広げて進み、そこまでの雲の厚さを測る（厚いほど暗い＝雲の下側の陰）
        float opticalDepth = 0.0f;
        float lightStep = 0.12f;
        float lightDistance = 0.0f;

        [loop]
        for (int j = 0; j < CLOUD_LIGHT_STEPS; ++j)
        {
            opticalDepth += CloudDensity(p + sun * (lightDistance + lightStep * 0.5f), true, params) * lightStep;
            lightDistance += lightStep;
            lightStep *= 1.6f;
        }

        // 光の減り方（Beer）と、雲の縁が少し暗く見える効果（powder）
        const float beer = exp(-opticalDepth);
        const float powder = 1.0f - exp(-2.0f * opticalDepth);
        const float sunVisibility = beer * lerp(1.0f, powder, 0.5f) * 2.0f;

        // 雲の上の方ほど空からの光を多く受ける
        const float h01 = (length(p) - EARTH_RADIUS - CLOUD_BOTTOM) / (CLOUD_TOP - CLOUD_BOTTOM);
        const float3 scattered = sunLight * phase * (4.0f * PI) * sunVisibility * 0.35f
                               + CLOUD_AMBIENT * (0.6f + 0.8f * h01);

        const float stepTransmittance = exp(-sigma * stepLength);
        light += T * scattered * (1.0f - stepTransmittance);
        T *= stepTransmittance;
    }

    // 遠い雲ほど空に溶かす（地平線ぎわの引き伸ばしとちらつきを隠す）
    const float fade = exp(-start / CLOUD_FADE_DISTANCE);
    transmittance = 1.0f - (1.0f - T) * fade;
    return light * fade;
}

#endif