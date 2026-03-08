// プログラムから送られたテクスチャ
Texture2D tex : register(t0);

// テクスチャの補間方法
SamplerState samp : register(s0); 

// 頂点シェーダーから受け取るデータ
struct PS_INPUT
{
    float4 Pos : SV_POSITION;
    float2 UV : TEXCOORD0;
    float3 Normal : NORMAL;
};

// ピクセルシェーダーのメイン関数
float4 main(PS_INPUT input) : SV_Target
{
    float4 texColor = tex.Sample(samp, input.UV);
    
   // 法線の正規化
    float3 N = normalize(input.Normal);

    // 光の方向
    float3 L = normalize(float3(1.0f, 1.0f, -1.0f));

    // 拡散反射
    float diffuse = saturate(dot(N, L));

    // 環境光
    float ambient = 0.2f;

    // 明るさ
    float brightness = diffuse + ambient;

    // 色
    float4 finalColor = texColor * float4(brightness, brightness, brightness, 1.0f);

    return finalColor;
}