// プログラムから送られたテクスチャ
Texture2D tex : register(t0);
SamplerState samp : register(s0);

cbuffer LightBuffer : register(b1)
{
    float3 sunDir; // 太陽や月の方向
    float time; // 時間（0.0: 昼 ～ 1.0: 夜）
    float3 skyColor; // スカイドームから取得した環境光の色
    float padding;
};

struct PS_INPUT
{
    float4 Pos : SV_POSITION;
    float2 UV : TEXCOORD0;
    float3 Normal : NORMAL;
    float Alpha : COLOR0;
};

float4 main(PS_INPUT input) : SV_Target
{
    float4 texColor = tex.Sample(samp, input.UV);
    
    // 法線の正規化
    float3 N = normalize(input.Normal);

    // 光の方向
    float3 L = normalize(float3(1.0f, 1.0f, -1.0f)); // 万が一 sunDir が 0 の場合でも明るさを保つための方向ベクトル

    // 拡散反射
    float diffuse = saturate(dot(N, L));

    // 環境光の計算 (skyColor が 0 の場合を考慮してデフォルトの明るさを設定)
    float3 defaultAmbient = float3(0.2f, 0.2f, 0.2f);
    float3 ambient = max(skyColor * 0.4f, defaultAmbient);

    // 時間帯によるライトの切り替え
    float3 defaultLightColor = float3(0.7f, 0.7f, 0.7f);
    float3 lightColor = lerp(float3(1.0f, 0.95f, 0.9f), float3(0.15f, 0.2f, 0.4f), time);
    lightColor = max(lightColor, defaultLightColor);

    // 明るさの合成
    float3 brightness = ambient + lightColor * diffuse;

    // 色
    float4 finalColor = texColor * float4(brightness, input.Alpha);

    return finalColor;
}