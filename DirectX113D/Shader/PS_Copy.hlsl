// オフスクリーンに描いたシーンを、そのまま画面へ転送するだけのシェーダー
// Phase2でブルームやトーンマップに差し替える差込口になる
Texture2D g_SceneTex : register(t0);
SamplerState g_Sampler : register(s0);

struct PS_IN
{
    float4 pos : SV_POSITION;
    float2 uv : TEXCOORD0;
};

float4 main(PS_IN input) : SV_TARGET
{
    return g_SceneTex.Sample(g_Sampler, input.uv);
}