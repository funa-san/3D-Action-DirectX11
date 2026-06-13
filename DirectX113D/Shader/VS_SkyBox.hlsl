cbuffer SkyBoxBuffer : register(b0)
{
    matrix wvp;
    float3 sunDir;
    float time;
    float2 screenSize;
    float2 padding;
};

struct VS_INPUT
{
    float3 Pos : POSITION;
};

struct PS_INPUT
{
    float4 Pos : SV_POSITION;
    float3 WorldPos : TEXCOORD0; // キューブの中心からの方向ベクトルとして使用
};

PS_INPUT VS_main(VS_INPUT input)
{
    PS_INPUT output;
    
    // 座標変換
    float4 pos = mul(float4(input.Pos, 1.0f), wvp);
    
    // 深度を常に最大(1.0)にするためのトリック（xyww）
    output.Pos = pos.xyww;
    
    // ローカル座標をそのままワールド方向ベクトルとして渡す
    output.WorldPos = input.Pos;
    
    return output;
}