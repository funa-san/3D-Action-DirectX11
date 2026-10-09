// プログラムから送られたテクスチャ
Texture2D tex : register(t0);
SamplerState samp : register(s0);

// LightingManager から毎フレーム供給されるシーン共通の光源情報
cbuffer LightBuffer : register(b1)
{
    float3 sunDir; // 面から光源へ向かう正規化ベクトル
    float timeOfDay; // 0.0:昼 ～ 1.0:夜
    
    float3 sunColor; // 直接光の色
    float sunIntensity; // 直接光の強さ
    
    float3 skyColor; // 上方向からの環境光
    float specularStrength; // スペキュラの強さ
    
    float3 groundColor; // 下方向からの環境光
    float padding0;
    
    float3 cameraPos; // 視点座標
    float padding1;
};

struct PS_INPUT
{
    float4 Pos : SV_POSITION;
    float2 UV : TEXCOORD0;
    float3 Normal : NORMAL;
    float3 WorldPos : TEXCOORD1;
    float Alpha : COLOR0;
};

float4 main(PS_INPUT input) : SV_Target
{
    float4 texColor = tex.Sample(samp, input.UV);

    float3 N = normalize(input.Normal);
    float3 L = sunDir; // CPU側で正規化済み
    float3 V = normalize(cameraPos - input.WorldPos);

    // --- 半球環境光 ---
    // 上を向いた面には空の色、下を向いた面には地面の照り返しを当てる。
    // 一律の環境光より立体感が出て、時間帯の変化も自然に反映される。
    float hemi = N.y * 0.5f + 0.5f;
    float3 ambient = lerp(groundColor, skyColor, hemi);

    // --- 拡散反射 ---
    // 素のランバートだと影側が真っ黒に潰れるため、
    // 車体のような曲面が滑らかに見えるハーフランバートを使う。
    float ndl = dot(N, L) * 0.5f + 0.5f;
    float diffuse = ndl * ndl;

    // --- 鏡面反射 ---
    // 車体にハイライトを乗せて金属感を出す
    float3 H = normalize(L + V);
    float spec = pow(saturate(dot(N, H)), 48.0f) * specularStrength;

    // --- 合成 ---
    float3 lighting = ambient + sunColor * sunIntensity * diffuse;
    float3 finalRGB = texColor.rgb * lighting + sunColor * spec * sunIntensity;

    return float4(finalRGB, texColor.a * input.Alpha);
}