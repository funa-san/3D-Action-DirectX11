cbuffer DissolveBuffer : register(b0)
{
    float g_threshold; // 0.0 (通常) ～ 1.0 (完全消滅)
    float3 padding;
};

struct PS_IN
{
    float4 pos : SV_POSITION;
    float2 uv : TEXCOORD0;
};

// 数学的な疑似乱数生成関数
float Hash(float2 p)
{
    float2 r = float2(
        dot(p, float2(127.1f, 311.7f)),
        dot(p, float2(269.5f, 183.3f))
    );
    return frac(sin(r.x) * 43758.5453123f);
}

// プロシージャルノイズ生成関数
float ProceduralNoise(float2 st)
{
    float2 i = floor(st);
    float2 f = frac(st);

    float a = Hash(i);
    float b = Hash(i + float2(1.0f, 0.0f));
    float c = Hash(i + float2(0.0f, 1.0f));
    float d = Hash(i + float2(1.0f, 1.0f));

    float2 u = f * f * (3.0f - 2.0f * f);
    return lerp(a, b, u.x) + (c - a) * u.y * (1.0f - u.x) + (d - b) * u.x * u.y;
}

float4 main(PS_IN input) : SV_TARGET
{
    // 画面の細かさを調整（数値を大きくするとザラザラの目が細かくなります）
    float noise = ProceduralNoise(input.uv * 50.0f);

    if (noise < g_threshold)
    {
        return float4(0.0f, 0.0f, 0.0f, 1.0f); // 黒く塗りつぶす
    }

    discard; // フェードしていない部分は描画を破棄して下の3Dシーンをそのまま通す
    return float4(0.0f, 0.0f, 0.0f, 0.0f);
}