// 行列データ
cbuffer ConstantBuffer : register(b0)
{
    matrix World;
    matrix View;
    matrix Projection;
    float4 UVScale;
}

// 頂点バッファ
struct VS_INPUT
{
    float3 Pos : POSITION; // 頂点座標
    float3 Normal : NORMAL; // 法線ベクトル
    float2 UV : TEXCOORD; // テクスチャ座標
};

// ピクセルシェーダーへ渡すデータ形式
struct PS_INPUT
{
    float4 Pos : SV_POSITION; // 画面上の最終的な位置
    float2 UV : TEXCOORD0; // 引き継ぐテクスチャ座標
    float3 Normal : NORMAL;
    float3 WorldPos : TEXCOORD1; // スペキュラ計算用のワールド座標
    float Alpha : COLOR0;
};

PS_INPUT main(VS_INPUT input)
{
    PS_INPUT output;

    // 座標変換
    float4 worldPos = mul(float4(input.Pos, 1.0f), World);
    float4 viewPos = mul(worldPos, View);
    output.Pos = mul(viewPos, Projection);

    // 視線ベクトルを求めるため、ワールド座標をそのまま渡す
    output.WorldPos = worldPos.xyz;

    // 法線の変換
    output.Normal = mul(input.Normal, (float3x3) World);

    // UVにスケールを掛ける
    output.UV = input.UV * UVScale.xy;

    output.Alpha = UVScale.z;

    return output;
}