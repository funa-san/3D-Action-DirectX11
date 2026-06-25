cbuffer MatrixBuffer : register(b0)
{
    matrix ViewProj; // カメラのビュー×プロジェクション行列
};

struct VS_INPUT
{
    float3 Pos : POSITION;
    float4 Col : COLOR;
};

struct PS_INPUT
{
    float4 Pos : SV_POSITION;
    float4 Col : COLOR;
};

PS_INPUT main(VS_INPUT input)
{
    PS_INPUT output;
    // ワールド座標の線を、直接カメラ空間に変換
    output.Pos = mul(float4(input.Pos, 1.0f), ViewProj);
    output.Col = input.Col;
    return output;
}