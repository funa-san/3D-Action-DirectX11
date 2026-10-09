// トーンマップ（ACES）と、その逆関数
// 最終合成（PS_Composite）で掛ける式と、空（PS_SkyBox）で打ち消す式を1か所に置き、係数が食い違わないようにする
#ifndef TONE_MAPPING_HLSLI
#define TONE_MAPPING_HLSLI

// ACES フィルミックの近似式の係数（y = x(ax+b) / (x(cx+d)+e)）
static const float ACES_A = 2.51f;
static const float ACES_B = 0.03f;
static const float ACES_C = 2.43f;
static const float ACES_D = 0.59f;
static const float ACES_E = 0.14f;

/**
 * ACESフィルミックトーンマップの近似式
 * 単純なclampと違い、明るい部分が白飛びせず滑らかに収束する
 */
float3 ACESFilmic(float3 x)
{
    return saturate((x * (ACES_A * x + ACES_B)) / (x * (ACES_C * x + ACES_D) + ACES_E));
}

/**
 * ACESFilmic の逆関数（トーンマップされる前の値に戻す）
 * y = x(ax+b) / (x(cx+d)+e) を x について解く（2次方程式の正の解）
 */
float3 InverseACESFilmic(float3 y)
{
    float3 qa = ACES_A - ACES_C * y;
    float3 qb = ACES_B - ACES_D * y;
    float3 qc = -ACES_E * y;
    return (-qb + sqrt(qb * qb - 4.0f * qa * qc)) / (2.0f * qa);
}

/**
 * start までは元の値のまま、そこから上は limit に向かってなめらかに近づける
 * （start で傾きが 1 のまま繋がるので、境目に段差ができない。逆関数に 1 以上を渡さないために使う）
 */
float3 SoftShoulder(float3 x, float start, float limit)
{
    float range = max(limit - start, 0.001f);
    return min(x, start) + range * (1.0f - exp(-max(x - start, 0.0f) / range));
}

#endif