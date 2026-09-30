// 空を描くピクセルシェーダー（大気散乱の式と、生成した雲で描く）
// 計算の中身は分けたファイルにある
//   SkyCommon.hlsli   : 定数バッファと共通の型
//   Atmosphere.hlsli  : 大気の散乱（空の色・日の光の色）
//   Clouds.hlsli      : 雲の形と明るさ
//   ToneMapping.hlsli : 後段のトーンマップを打ち消す式（PS_Composite と共通）
#include "SkyCommon.hlsli"
#include "Atmosphere.hlsli"
#include "Clouds.hlsli"
#include "ToneMapping.hlsli"

static const float SUN_DISC_INTENSITY = 30.0f; // 太陽そのものの明るさ（1 を大きく超えるので、ブルームで光る）
static const float HORIZON_MIN_Y = 0.03f; // 空の色は、この高さ（約1.7°）より下を同じ色にする
static const float SHOULDER_START = 0.75f; // 画面の明るさがここを超えたら、白へなめらかに丸め始める
static const float SHOULDER_LIMIT = 0.95f; // 丸めた先の上限（1 に近いほど太陽のまわりが白く飛ぶ）

/// 画素ごとに決まった 0〜1 の乱数
float PixelJitter(float2 pixel)
{
    return frac(sin(dot(pixel, float2(12.9898f, 78.233f))) * 43758.5453f);
}

/**
 * 大気と雲から、その方向の色（ガンマ空間）を作る
 * @param dir 視線の向き
 * @param pixel 画面上の位置（雲の縞を消す乱数に使う）
 */
float3 ComputeSkyColor(float3 dir, float2 pixel)
{
    // 地平線ぎわより下は同じ色で埋める（コースの地面が途切れた先も空が続いて見えるように）
    float3 skyDir = dir;
    skyDir.y = max(skyDir.y, HORIZON_MIN_Y);
    skyDir = normalize(skyDir);

    const float3 sun = normalize(sunDir);
    float3 viewTransmittance;
    float3 radiance = ComputeAtmosphere(skyDir, sun, haze, viewTransmittance);

    // 太陽の円盤（夕方は視線方向の大気で青が抜けて、自然に赤くなる）
    const float sunDisc = smoothstep(cos(0.016f), cos(0.013f), dot(skyDir, sun));
    radiance += sunDisc * SUN_DISC_INTENSITY * viewTransmittance;

    // 雲を重ねる（雲には地平線で止めていない本当の向きを使う。止めた向きを使うと縦の筋になる）
    CloudParams clouds;
    clouds.coverage = cloudCoverage;
    clouds.scale = cloudScale;
    clouds.density = cloudDensity;
    clouds.offset = cloudOffset;
    clouds.haze = haze;

    float cloudTransmittance;
    const float3 cloudLight = MarchClouds(dir, sun, PixelJitter(pixel), clouds, cloudTransmittance);
    radiance = radiance * cloudTransmittance + cloudLight;

    // 夜は暗くする（今の時間帯は昼と夜の見た目を補間する方式なので、それに合わせて落とす）
    radiance *= brightness * lerp(1.0f, 0.03f, saturate(timeOfDay));

    // エンジンは色をガンマ空間で扱っているので、線形の明るさをガンマに直す
    return pow(max(radiance, 0.0f), 1.0f / 2.2f);
}

float4 PS_main(SKY_PS_INPUT input) : SV_Target
{
    float3 color = ComputeSkyColor(normalize(input.WorldPos), input.Pos.xy);

    // 後段の露出と ACES トーンマップを先に打ち消し、ここで作った色のまま画面に出す
    // （打ち消さないと ACES で青が白っぽく褪せる。明るい所は白の手前でなめらかに丸めてから打ち消す）
    if (toneMapCompensation > 0.5f)
    {
        color = InverseACESFilmic(SoftShoulder(color, SHOULDER_START, SHOULDER_LIMIT)) / exposure;
    }

    return float4(color, 1.0f);
}