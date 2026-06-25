struct PS_INPUT
{
    float4 Pos : SV_POSITION;
    float4 Col : COLOR;
};

float4 main(PS_INPUT input) : SV_Target
{
    // 頂点から渡されてきた色をそのまま出力
    return input.Col;
}