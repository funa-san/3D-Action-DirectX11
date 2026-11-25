// 空を描くピクセルシェーダー（パノラマ画像を視線の向きで引く）
//   SkyCommon.hlsli   : 定数バッファと共通の型
//   ToneMapping.hlsli : 後段のトーンマップを打ち消す式（PS_Composite と共通）
#include "SkyCommon.hlsli"
#include "ToneMapping.hlsli"

Texture2D skyTexture : register(t0); // 正距円筒図法のパノラマ画像（横 = 経度、縦 = 緯度）
SamplerState skySampler : register(s0);

static const float SHOULDER_START = 0.75f; // 画面の明るさがここを超えたら、白へなめらかに丸め始める
static const float SHOULDER_LIMIT = 0.95f; // 丸めた先の上限（1 に近いほど太陽のまわりが白く飛び、ブルームで光る）

float4 PS_main(SKY_PS_INPUT input) : SV_Target
{
    // 画面の位置から視線の向きを求める（遠くの面の点を逆変換すると、そのまま向きになる）
    float4 farPoint = mul(float4(input.Ndc, 1.0f, 1.0f), invViewProj);
    float3 dir = normalize(farPoint.xyz);

    // 地平線より下は、地平線ぎわの色で埋める（画像の下半分は空の映り込みなので使わない）
    dir.y = max(dir.y, horizonMinY);
    dir = normalize(dir);

    // 向き → 経度・緯度 → 画像の位置
    // 経度は +Z（前）を 0、+X（右）へ回る向きを正にする（内側から見て、画像の右へ進む向き）
    float u = atan2(dir.x, dir.z) / (2.0f * PI) + 0.5f + rotation;
    float v = acos(clamp(dir.y, -1.0f, 1.0f)) / PI;

    // 横の継ぎ目でミップの選び方が崩れないよう、いちばん細かい段を直接読む
    // （画像は画面より細かいので、縮小のちらつきはほとんど出ない）
    float3 color = skyTexture.SampleLevel(skySampler, float2(u, v), 0.0f).rgb * brightness;

    // 後段の露出と ACES トーンマップを先に打ち消し、画像の色のまま画面に出す
    // （打ち消さないと ACES で青が白っぽく褪せる。明るい所は白の手前でなめらかに丸めてから打ち消す）
    if (toneMapCompensation > 0.5f)
    {
        color = InverseACESFilmic(SoftShoulder(color, SHOULDER_START, SHOULDER_LIMIT)) / exposure;
    }

    return float4(color, 1.0f);
}
