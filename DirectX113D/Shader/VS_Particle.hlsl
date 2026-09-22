// パーティクル用の頂点シェーダー
cbuffer ParticleBuffer : register(b0)
{
    matrix viewProj;
};

struct VS_IN
{
    float3 pos : POSITION;
    float2 uv : TEXCOORD0;
    float4 color : COLOR0;
};

struct PS_IN
{
    float4 pos : SV_POSITION;
    float2 uv : TEXCOORD0;
    float4 color : COLOR0;
};

PS_IN main(VS_IN input)
{
    PS_IN output;
    output.pos = mul(float4(input.pos, 1.0f), viewProj);
    output.uv = input.uv;
    output.color = input.color;
    return output;
}