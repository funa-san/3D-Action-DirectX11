// 分離可能ガウシアンブラー
Texture2D g_Tex : register(t0);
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

float4 main(PS_IN input) : SV_TARGET
{
    // 9タップのガウシアン重み（中心 + 左右4つずつ）
    const float weights[5] = { 0.2270270f, 0.1945946f, 0.1216216f, 0.0540540f, 0.0162162f };

    float3 result = g_Tex.Sample(g_Sampler, input.uv).rgb * weights[0];

    [unroll]
    for (int i = 1; i < 5; ++i)
    {
        float2 offset = blurDirection * (float) i;
        result += g_Tex.Sample(g_Sampler, input.uv + offset).rgb * weights[i];
        result += g_Tex.Sample(g_Sampler, input.uv - offset).rgb * weights[i];
    }

    return float4(result, 1.0f);
}