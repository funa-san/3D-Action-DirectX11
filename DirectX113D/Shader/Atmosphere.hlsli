// 大気の1回散乱（空の色と、日の光の色）
// 長さの単位は km。地球を中心に置いた座標で計算する
#ifndef ATMOSPHERE_HLSLI
#define ATMOSPHERE_HLSLI

#include "SkyCommon.hlsli"

// ---- 大気の定数（地球の実際の値に近いもの） ----
static const float EARTH_RADIUS = 6360.0f;
static const float ATMOSPHERE_RADIUS = 6420.0f;
static const float3 RAYLEIGH_BETA = float3(5.8e-3f, 13.5e-3f, 33.1e-3f); // 空気の散乱（波長が短い青ほど強い＝空が青い理由）
static const float MIE_BETA = 21e-3f; // もや・ちりの散乱（色によらないので白っぽい）
static const float RAYLEIGH_HEIGHT = 8.0f; // 空気の濃さが 1/e になる高さ
static const float MIE_HEIGHT = 1.2f; // もやの濃さが 1/e になる高さ（低い所に溜まる）
static const float MIE_G = 0.76f; // もやが光を前へ散らす強さ（太陽のまわりが明るくなる）
static const float SUN_INTENSITY = 20.0f; // 大気を照らす太陽の強さ
static const int VIEW_SAMPLES = 16; // 視線を区切る数
static const int LIGHT_SAMPLES = 8; // 各点から太陽までを区切る数

/**
 * 原点中心の球と光線の交点のうち、遠い方までの距離
 * 球の内側から出る光線なので、必ず前方に1つ当たる（当たらなければ -1）
 */
float RayToSphereFar(float3 origin, float3 dir, float radius)
{
    float b = dot(origin, dir);
    float c = dot(origin, origin) - radius * radius;
    float d = b * b - c;
    if (d < 0.0f)
        return -1.0f;
    return -b + sqrt(d);
}

/**
 * その方向から目に届く空の明るさ（線形）を、1回散乱の大気で求める
 * @param dir 視線の向き
 * @param sun 太陽の向き
 * @param hazeScale もやの濃さの倍率
 * @param viewTransmittance 視線方向の大気の透けやすさ（太陽の円盤の色に使う）
 */
float3 ComputeAtmosphere(float3 dir, float3 sun, float hazeScale, out float3 viewTransmittance)
{
    const float3 origin = float3(0.0f, EARTH_RADIUS + 0.001f, 0.0f); // 地面から 1m の高さ
    const float rayLength = RayToSphereFar(origin, dir, ATMOSPHERE_RADIUS);

    float3 rayleighSum = 0.0f;
    float3 mieSum = 0.0f;
    float rayleighDepth = 0.0f; // 目からここまでの空気の量
    float mieDepth = 0.0f; // 目からここまでのもやの量

    [loop]
    for (int i = 0; i < VIEW_SAMPLES; ++i)
    {
        // 近くほど細かく区切る（空気は地面近くほど濃いので、等間隔だと地平線ぎわの色が黄色く乱れる）
        const float a0 = (float) i / VIEW_SAMPLES;
        const float a1 = (float) (i + 1) / VIEW_SAMPLES;
        const float am = (a0 + a1) * 0.5f;
        const float segment = rayLength * (a1 * a1 - a0 * a0);
        const float3 p = origin + dir * (rayLength * am * am);

        const float height = length(p) - EARTH_RADIUS;
        const float rayleighAmount = exp(-height / RAYLEIGH_HEIGHT) * segment;
        const float mieAmount = exp(-height / MIE_HEIGHT) * segment * hazeScale;
        rayleighDepth += rayleighAmount;
        mieDepth += mieAmount;

        // この点から太陽までの空気の量（途中で地面に当たるなら、この点は地球の影に入っている）
        const float lightSegment = RayToSphereFar(p, sun, ATMOSPHERE_RADIUS) / LIGHT_SAMPLES;
        float rayleighLightDepth = 0.0f;
        float mieLightDepth = 0.0f;
        bool isInShadow = false;

        [loop]
        for (int j = 0; j < LIGHT_SAMPLES; ++j)
        {
            const float3 q = p + sun * (lightSegment * (j + 0.5f));
            const float lightHeight = length(q) - EARTH_RADIUS;
            if (lightHeight < 0.0f)
            {
                isInShadow = true;
                break;
            }
            rayleighLightDepth += exp(-lightHeight / RAYLEIGH_HEIGHT) * lightSegment;
            mieLightDepth += exp(-lightHeight / MIE_HEIGHT) * lightSegment * hazeScale;
        }
        if (isInShadow)
            continue;

        // 太陽→この点→目 と通る間に、空気ともやで減った後の光の割合
        const float3 attenuation = exp(-(RAYLEIGH_BETA * (rayleighDepth + rayleighLightDepth)
                                       + MIE_BETA * 1.1f * (mieDepth + mieLightDepth)));
        rayleighSum += rayleighAmount * attenuation;
        mieSum += mieAmount * attenuation;
    }

    // 光を散らす向きの偏り（空気はほぼ均等、もやは前方＝太陽のまわりに強い）
    const float mu = dot(dir, sun);
    const float rayleighPhase = 3.0f / (16.0f * PI) * (1.0f + mu * mu);
    const float g2 = MIE_G * MIE_G;
    const float miePhase = 3.0f / (8.0f * PI) * ((1.0f - g2) * (1.0f + mu * mu))
                         / ((2.0f + g2) * pow(1.0f + g2 - 2.0f * MIE_G * mu, 1.5f));

    viewTransmittance = exp(-(RAYLEIGH_BETA * rayleighDepth + MIE_BETA * 1.1f * mieDepth));
    return SUN_INTENSITY * (rayleighSum * RAYLEIGH_BETA * rayleighPhase + mieSum * MIE_BETA * miePhase);
}

/**
 * ある高さから太陽の方を見た時の大気の透けやすさ（その高さに当たる日の光の色。夕方は赤くなる）
 * @param sun 太陽の向き
 * @param heightKm 地面からの高さ（km）
 * @param hazeScale もやの濃さの倍率
 */
float3 SunTransmittance(float3 sun, float heightKm, float hazeScale)
{
    const float3 origin = float3(0.0f, EARTH_RADIUS + heightKm, 0.0f);
    const float segment = RayToSphereFar(origin, sun, ATMOSPHERE_RADIUS) / LIGHT_SAMPLES;
    float rayleighDepth = 0.0f;
    float mieDepth = 0.0f;

    [loop]
    for (int j = 0; j < LIGHT_SAMPLES; ++j)
    {
        const float height = length(origin + sun * (segment * (j + 0.5f))) - EARTH_RADIUS;
        if (height < 0.0f)
            return 0.0f; // 太陽が地平線の下
        rayleighDepth += exp(-height / RAYLEIGH_HEIGHT) * segment;
        mieDepth += exp(-height / MIE_HEIGHT) * segment * hazeScale;
    }
    return exp(-(RAYLEIGH_BETA * rayleighDepth + MIE_BETA * 1.1f * mieDepth));
}

#endif