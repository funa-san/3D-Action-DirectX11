// 空を描く頂点シェーダー（画面全体を覆う大きな三角形1枚を、一番奥に描く）
// 頂点バッファは使わず、頂点番号 0〜2 から位置を作る
#include "SkyCommon.hlsli"

SKY_PS_INPUT VS_main(uint vertexId : SV_VertexID)
{
    // (-1,-1) (-1,3) (3,-1) の三角形で、画面 (-1〜1) をすき間なく覆う
    float2 ndc = float2((vertexId == 2) ? 3.0f : -1.0f, (vertexId == 1) ? 3.0f : -1.0f);

    SKY_PS_INPUT output;
    output.Pos = float4(ndc, 1.0f, 1.0f); // z = w なので深度は 1.0（一番奥）
    output.Ndc = ndc;
    return output;
}
