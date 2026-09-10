// 全画面を覆う三角形を頂点バッファ無しで生成する頂点シェーダー
// 頂点IDから直接座標を計算するため、VB/IBの確保もInputLayoutも不要になる
struct PS_IN
{
    float4 pos : SV_POSITION;
    float2 uv : TEXCOORD0;
};

PS_IN main(uint id : SV_VertexID)
{
    PS_IN output;

    // id=0 -> (0,0) / id=1 -> (2,0) / id=2 -> (0,2)
    output.uv = float2((id << 1) & 2, id & 2);

    // UVを射影座標へ変換する（Y方向は反転させる）
    output.pos = float4(output.uv * float2(2.0f, -2.0f) + float2(-1.0f, 1.0f), 0.0f, 1.0f);

    return output;
}