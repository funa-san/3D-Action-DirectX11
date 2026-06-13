// テクスチャとサンプラーステートの定義
Texture2D g_SkyTex : register(t0);
SamplerState g_Sampler : register(s0);

cbuffer SkyBoxBuffer : register(b0)
{
    matrix wvp;
    // 必要に応じて、テクスチャの明るさを調整するパラメータなどを残せます
};

struct PS_INPUT
{
    float4 Pos : SV_POSITION;
    float3 WorldPos : TEXCOORD0; // 頂点のローカル座標（＝中心からの方向）
};

float4 PS_main(PS_INPUT input) : SV_Target
{
    float3 dir =
        normalize(input.WorldPos);

    float2 uv;

    uv.x =
        atan2(dir.z, dir.x)
        / (2.0 * 3.14159265)
        + 0.5;

    uv.y =
        asin(-dir.y)
        / 3.14159265
        + 0.5;

    return
        g_SkyTex.Sample(
            g_Sampler,
            uv
        );
}