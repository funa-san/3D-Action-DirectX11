// パーティクル用のピクセルシェーダー
Texture2D g_Tex : register(t0);
SamplerState g_Sampler : register(s0);

struct PS_IN
{
    float4 pos : SV_POSITION;
    float2 uv : TEXCOORD0;
    float4 color : COLOR0;
};

float4 main(PS_IN input) : SV_TARGET
{
    float4 tex = g_Tex.Sample(g_Sampler, input.uv);
    return tex * input.color;
}