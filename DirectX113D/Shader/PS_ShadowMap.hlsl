struct PS_INPUT
{
    float4 Pos : SV_POSITION;
};

// 戻り値のセマンティクスを SV_Target (色) に指定します
float4 main(PS_INPUT input) : SV_Target
{
    // 影のパスでは「深さ」が自動的に記録されるだけで色は画面に出ません。
    // そのため、コンパイルを通すための適当なダミーの色（黒）を返しておけばOKです！
    return float4(0.0f, 0.0f, 0.0f, 1.0f);
}