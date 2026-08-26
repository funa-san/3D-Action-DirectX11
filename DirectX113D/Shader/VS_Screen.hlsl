struct VS_IN
{
    float3 pos : POSITION;
    float2 uv : TEXCOORD0;
};

struct PS_IN
{
    float4 pos : SV_POSITION;
    float2 uv : TEXCOORD0;
};

PS_IN main(VS_IN input)
{
    PS_IN output;
    output.pos = float4(input.pos, 1.0f);
    output.uv = input.uv;
    return output;
}