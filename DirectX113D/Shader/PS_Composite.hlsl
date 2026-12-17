// 最終合成シェーダー
// シーンとブルームを合成し、HDRからLDRへ変換（トーンマップ）してから
// ビネットと色調補正をかける
Texture2D g_SceneTex : register(t0);
Texture2D g_BloomTex : register(t1);
SamplerState g_Sampler : register(s0);

cbuffer PostProcessBuffer : register(b0)
{
    float2 blurDirection;
    float bloomThreshold;
    float bloomKnee;

    float bloomIntensity;
    float exposure;
    float saturation;
    float contrast;

    float speedBlur; // 速度連動ラジアルブラーの強さ
    float chromaticAberration; // 色収差の強さ
    float gradeStrength; // ティール&オレンジの適用量
    float blurInnerRadius; // この半径の内側は効果を掛けない

    float blurOuterRadius; // この半径でブラーが最大になる（内側の半径との間で少しずつ強くなる）
    float speedLines; // 加速線の濃さ（0で出ない）
    float speedLineDensity; // 加速線の数の割合（0〜1、1で全部の線が出る）
    float time; // 起動からの秒数（加速線を出し直すのに使う）
};

struct PS_IN
{
    float4 pos : SV_POSITION;
    float2 uv : TEXCOORD0;
};

// ACES トーンマップ（空のシェーダーが打ち消す逆関数と同じ係数を使うため、共通のファイルに置いている）
#include "ToneMapping.hlsli"

static const float PI = 3.14159265f;

// ブラーの流れの長さ（amount = 1 の時に、中心までの距離の何割を流すか）
static const float RADIAL_BLUR_LENGTH = 0.15f;

// ブラーのサンプルの最小・最大の数と、サンプル同士の間隔の目安（ピクセル）
static const int RADIAL_MIN_SAMPLES = 4;
static const int RADIAL_MAX_SAMPLES = 24;
static const float RADIAL_SAMPLE_SPACING_PX = 4.0f;

// 加速線：画面を角度で何本に分けるか・1秒に何回出し直すか
static const uint SPEED_LINE_COUNT = 72;
static const float SPEED_LINE_RATE = 5.0f;

/**
 * ピクセルごとに 0〜1 の値を返す（Interleaved Gradient Noise）
 * ブラーのサンプル位置をピクセルごとにずらし、「同じ絵が数枚重なった段」を細かいざらつきに変える
 */
float InterleavedGradientNoise(float2 pixel)
{
    return frac(52.9829189f * frac(dot(pixel, float2(0.06711056f, 0.00583715f))));
}

/**
 * 整数から乱数を作る（Wang hash）。sin を使う方法と違い、大きな数でも偏らない
 */
uint WangHash(uint s)
{
    s = (s ^ 61u) ^ (s >> 16);
    s *= 9u;
    s = s ^ (s >> 4);
    s *= 0x27d4eb2du;
    s = s ^ (s >> 15);
    return s;
}

float Random01(uint seed)
{
    return (float) (WangHash(seed) & 0xffffffu) / 16777216.0f;
}

/**
 * 中心から放射状に流れるブラー（色収差も同じループで行う）
 * @param amount 流れる長さ（0ならそのまま1回だけ読む）
 * @param caScale 色収差で赤と青をずらす割合（0ならずらさない）
 * @param jitter 0〜1。サンプルの位置をピクセルごとにずらす量
 * @param texSize シーンの大きさ（ピクセル）。流れる長さに合わせてサンプル数を決めるのに使う
 */
float3 SampleSceneRadial(float2 uv, float amount, float caScale, float jitter, float2 texSize)
{
    const float2 center = float2(0.5f, 0.5f);
    const float2 fromCenter = uv - center;

    // 流れる長さをピクセルで出し、間隔が RADIAL_SAMPLE_SPACING_PX 前後になる数だけ読む。
    // 以前は8回に固定していたため、流れが長い外側では絵が8枚に分かれて見え、
    // その「分かれ始める所」が境目の線として見えていた
    const float lengthPx = length(fromCenter * texSize) * amount * RADIAL_BLUR_LENGTH;
    const int count = (int) clamp(ceil(lengthPx / RADIAL_SAMPLE_SPACING_PX),
        (float) RADIAL_MIN_SAMPLES, (float) RADIAL_MAX_SAMPLES);

    float3 result = 0.0f;
    float weightSum = 0.0f;

    // サンプル数がピクセルごとに変わるので [loop] にし、SampleLevel で読む
    // （シーンにミップは無いので、Sample と同じ結果になる）
    [loop]
    for (int i = 0; i < count; ++i)
    {
        // jitter でピクセルごとに位置をずらし、遠いサンプルほど軽くして流れの端をぼかす
        const float t = ((float) i + jitter) / (float) count;
        const float weight = 1.0f - t * 0.5f;
        const float scale = 1.0f - amount * RADIAL_BLUR_LENGTH * t;

        float3 c;
        [branch]
        if (caScale > 0.0001f)
        {
            // 赤は外へ、青は内へ少しずらす（以前の uv ± fromCenter * ca と同じずれ方）
            c.r = g_SceneTex.SampleLevel(g_Sampler, fromCenter * scale * (1.0f + caScale) + center, 0).r;
            c.g = g_SceneTex.SampleLevel(g_Sampler, fromCenter * scale + center, 0).g;
            c.b = g_SceneTex.SampleLevel(g_Sampler, fromCenter * scale * (1.0f - caScale) + center, 0).b;
        }
        else
        {
            c = g_SceneTex.SampleLevel(g_Sampler, fromCenter * scale + center, 0).rgb;
        }

        result += c * weight;
        weightSum += weight;
    }

    return result / weightSum;
}

/**
 * 加速線（画面の外側から中心へ向かう細い線）の濃さを 0〜1 で返す
 * @param fromCenter 中心からのずれ（uv）
 * @param aspect 画面の横 / 縦。円になるように横を伸ばす
 */
float SpeedLineMask(float2 fromCenter, float aspect)
{
    const float2 p = float2(fromCenter.x * aspect, fromCenter.y);
    const float r = length(p); // 0.5 で画面の上下の端

    // 角度で SPEED_LINE_COUNT 本の区画に分け、区画ごとに1本の線を出すか決める
    const float angle01 = atan2(p.y, p.x) / (2.0f * PI) + 0.5f;
    const float cellF = angle01 * (float) SPEED_LINE_COUNT;
    const uint cell = ((uint) floor(cellF)) % SPEED_LINE_COUNT;
    const float local = frac(cellF);

    // 線ごとに時間をずらして出し直す（全部が同時にちらつかないように）
    const float cycleF = time * SPEED_LINE_RATE + Random01(cell * 3u + 1u);
    const uint cycle = (uint) floor(cycleF);
    const float life = frac(cycleF);
    const uint seed = cell * 7919u + cycle * 104729u;

    // 出すかどうか（speedLineDensity の割合だけ出る）
    if (Random01(seed) >= speedLineDensity)
    {
        return 0.0f;
    }

    // 区画の中の位置と太さ。角度で太さを決めるので、外ほど太く中心へ向かって細くなる
    const float linePos = 0.2f + 0.6f * Random01(seed + 1u);
    const float halfWidth = 0.04f + 0.06f * Random01(seed + 2u);
    const float across = saturate(1.0f - abs(local - linePos) / halfWidth);

    // 内側の端：出ている間に少しずつ中心へ伸びる。端はぼかして切れ目を見せない
    const float startR = 0.30f + 0.20f * Random01(seed + 3u) - 0.08f * life;
    const float along = smoothstep(startR, startR + 0.15f, r);

    // 出てから消えるまで、ふわっと出てふわっと消える
    const float fade = sin(life * PI);

    return across * across * along * fade;
}

float4 main(PS_IN input) : SV_TARGET
{
    float2 fromCenter = input.uv - 0.5f;

    // --- 外周マスク ---
    // 中心からの距離が blurInnerRadius を超えた分だけ効果を強めていく。
    // 注視する中央（自車）を鮮明に保ったまま、周辺だけを流すことで
    // 「自分は止まっていて景色が飛んでいく」という加速感が生まれる。
    float dist = length(fromCenter) * 1.41421356f; // 0:中心 ～ 1:隅
    float outerRadius = max(blurOuterRadius, blurInnerRadius + 0.05f);
    float edgeMask = smoothstep(blurInnerRadius, outerRadius, dist);

    float blurAmount = speedBlur * edgeMask;
    float caAmount = chromaticAberration * edgeMask;

    // --- 放射ブラーと色収差 ---
    // マスクを掛けているため、中央では一切ぼけず色もズレない
    float3 sharp = g_SceneTex.SampleLevel(g_Sampler, input.uv, 0).rgb;
    float3 scene = sharp;
    if (blurAmount > 0.001f || caAmount > 0.001f)
    {
        float2 texSize;
        g_SceneTex.GetDimensions(texSize.x, texSize.y);

        float jitter = InterleavedGradientNoise(input.pos.xy);
        float3 blurred = SampleSceneRadial(input.uv, blurAmount, caAmount * 0.01f, jitter, texSize);

        // 流れる長さだけでなく、ぼかした絵を混ぜる割合もマスクで少しずつ上げる。
        // 長さと割合の両方が 0 から滑らかに増えるので、中央との境目が線にならない
        scene = lerp(sharp, blurred, edgeMask);
    }

    float3 bloom = g_BloomTex.Sample(g_Sampler, input.uv).rgb;

    // 露出を掛けてからブルームを加算する
    float3 color = scene * exposure + bloom * bloomIntensity;

    // HDR -> LDR
    color = ACESFilmic(color);

    // --- カラーグレード ---
    // 影をわずかに寒色、ハイライトをわずかに暖色へ寄せる。
    float luma = dot(color, float3(0.2126f, 0.7152f, 0.0722f));
    const float3 SHADOW_TINT = float3(0.96f, 0.99f, 1.04f);
    const float3 HIGHLIGHT_TINT = float3(1.04f, 1.01f, 0.97f);
    float3 tint = lerp(SHADOW_TINT, HIGHLIGHT_TINT, smoothstep(0.0f, 1.0f, luma));
    color = lerp(color, color * tint, gradeStrength);

    // --- 彩度 ---
    luma = dot(color, float3(0.2126f, 0.7152f, 0.0722f));
    color = lerp(luma.xxx, color, saturation);

    // --- コントラスト ---
    color = saturate((color - 0.5f) * contrast + 0.5f);

    // --- 加速線 ---
    // トーンマップの後に白へ少し寄せる（明るさの計算に左右されず、濃さを数値どおりに保つ）。
    // ブラーと同じマスクを掛けるので、中央には出ない
    if (speedLines > 0.001f)
    {
        float2 texSize;
        g_SceneTex.GetDimensions(texSize.x, texSize.y);
        float lines = SpeedLineMask(fromCenter, texSize.x / texSize.y) * edgeMask;
        color = lerp(color, float3(1.0f, 1.0f, 1.0f), saturate(lines * speedLines));
    }

    return float4(color, 1.0f);
}