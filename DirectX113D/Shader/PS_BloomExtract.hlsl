// 明るい部分だけを抜き出すシェーダー
Texture2D g_SceneTex : register(t0);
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

    float blurOuterRadius; // この半径でブラーが最大になる（PS_Composite だけが使う）
    float speedLines; // 加速線の濃さ（PS_Composite だけが使う）
    float speedLineDensity; // 加速線の数の割合（PS_Composite だけが使う）
    float time; // 起動からの秒数（PS_Composite だけが使う）
};

struct PS_IN
{
    float4 pos : SV_POSITION;
    float2 uv : TEXCOORD0;
};

float4 main(PS_IN input) : SV_TARGET
{
    float3 color = g_SceneTex.Sample(g_Sampler, input.uv).rgb * exposure;

    // RGBのうち最も明るい成分を、そのピクセルの明るさとして扱う
    float brightness = max(color.r, max(color.g, color.b));

    // しきい値付近をなだらかに繋ぐ
    float soft = brightness - bloomThreshold + bloomKnee;
    soft = clamp(soft, 0.0f, 2.0f * bloomKnee);
    soft = soft * soft / (4.0f * bloomKnee + 0.00001f);

    float contribution = max(soft, brightness - bloomThreshold);
    contribution /= max(brightness, 0.00001f);

    return float4(color * contribution, 1.0f);
}