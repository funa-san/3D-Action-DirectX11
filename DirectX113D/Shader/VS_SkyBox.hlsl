// 空を描く頂点シェーダー（キューブの内側を、カメラの位置に関係なく一番奥に描く）
#include "SkyCommon.hlsli"

struct VS_INPUT
{
    float3 Pos : POSITION;
};

SKY_PS_INPUT VS_main(VS_INPUT input)
{
    SKY_PS_INPUT output;

    // 座標変換
    float4 pos = mul(float4(input.Pos, 1.0f), wvp);

    // 深度を常に最大(1.0)にするためのトリック（xyww）
    output.Pos = pos.xyww;

    // ローカル座標をそのままワールド方向ベクトルとして渡す
    output.WorldPos = input.Pos;

    return output;
}