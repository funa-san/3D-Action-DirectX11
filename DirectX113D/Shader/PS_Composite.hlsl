// 最終合成シェーダー
// シーンとブルームを合成し、HDRからLDRへ変換（トーンマップ）してから
// ビネットと色調補正をかける
Texture2D g_SceneTex : register(t0);
Texture2D g_BloomTex : register(t1);
SamplerState g_Sampler : register(s0);

cbuffer PostProcessBuffer : register(b0)
{
    float2 blurDirection;
    float bloomThreshold;
    float bloomKnee;

    float bloomIntensity;
    float exposure;
    float saturation;
    float contrast;

    float speedBlur; // 速度連動ラジアルブラーの強さ
    float chromaticAberration; // 色収差の強さ
    float gradeStrength; // ティール&オレンジの適用量
    float blurInnerRadius; // この半径の内側は効果を掛けない
};

struct PS_IN
{
    float4 pos : SV_POSITION;
    float2 uv : TEXCOORD0;
};

// ACESフィルミックトーンマップの近似式
// 単純なclampと違い、明るい部分が白飛びせず滑らかに収束する
float3 ACESFilmic(float3 x)
{
    const float a = 2.51f;
    const float b = 0.03f;
    const float c = 2.43f;
    const float d = 0.59f;
    const float e = 0.14f;
    return saturate((x * (a * x + b)) / (x * (c * x + d) + e));
}

/**
 * 中心から放射状に流れるブラー
 * @param amount 0なら1回サンプリングで即座に返す（中央部の負荷も掛からない）
 */
float3 SampleSceneRadial(float2 uv, float amount)
{
    // マスクで除外された中央部と停止中は、ぼかさずそのまま返す
    if (amount < 0.001f)
    {
        return g_SceneTex.Sample(g_Sampler, uv).rgb;
    }

    const int SAMPLE_COUNT = 8;
    const float2 center = float2(0.5f, 0.5f);

    float3 result = 0.0f;

    [unroll]
    for (int i = 0; i < SAMPLE_COUNT; ++i)
    {
        // 中心へ向かって少しずつ縮めた位置を重ねる
        float t = (float) i / (float) SAMPLE_COUNT;
        float scale = 1.0f - amount * 0.15f * t;
        result += g_SceneTex.Sample(g_Sampler, (uv - center) * scale + center).rgb;
    }

    return result / (float) SAMPLE_COUNT;
}

float4 main(PS_IN input) : SV_TARGET
{
    float2 fromCenter = input.uv - 0.5f;

    // --- 外周マスク ---
    // 中心からの距離が blurInnerRadius を超えた分だけ効果を強めていく。
    // 注視する中央（自車）を鮮明に保ったまま、周辺だけを流すことで
    // 「自分は止まっていて景色が飛んでいく」という加速感が生まれる。
    float dist = length(fromCenter) * 1.41421356f; // 0:中心 ～ 1:隅
    float edgeMask = smoothstep(blurInnerRadius, 1.0f, dist);

    float blurAmount = speedBlur * edgeMask;
    float caAmount = chromaticAberration * edgeMask;

    // --- 色収差 ---
    // マスクを掛けているため、中央では一切色がズレない
    float3 scene;
    if (caAmount > 0.001f)
    {
        float2 caOffset = fromCenter * caAmount * 0.01f;
        scene.r = SampleSceneRadial(input.uv + caOffset, blurAmount).r;
        scene.g = SampleSceneRadial(input.uv, blurAmount).g;
        scene.b = SampleSceneRadial(input.uv - caOffset, blurAmount).b;
    }
    else
    {
        scene = SampleSceneRadial(input.uv, blurAmount);
    }

    float3 bloom = g_BloomTex.Sample(g_Sampler, input.uv).rgb;

    // 露出を掛けてからブルームを加算する
    float3 color = scene * exposure + bloom * bloomIntensity;

    // HDR -> LDR
    color = ACESFilmic(color);

    // --- カラーグレード ---
    // 影をわずかに寒色、ハイライトをわずかに暖色へ寄せる。
    float luma = dot(color, float3(0.2126f, 0.7152f, 0.0722f));
    const float3 SHADOW_TINT = float3(0.96f, 0.99f, 1.04f);
    const float3 HIGHLIGHT_TINT = float3(1.04f, 1.01f, 0.97f);
    float3 tint = lerp(SHADOW_TINT, HIGHLIGHT_TINT, smoothstep(0.0f, 1.0f, luma));
    color = lerp(color, color * tint, gradeStrength);

    // --- 彩度 ---
    luma = dot(color, float3(0.2126f, 0.7152f, 0.0722f));
    color = lerp(luma.xxx, color, saturation);

    // --- コントラスト ---
    color = saturate((color - 0.5f) * contrast + 0.5f);

    return float4(color, 1.0f);
}