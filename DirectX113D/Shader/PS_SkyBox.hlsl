// 空を描くピクセルシェーダー
// 「式で描く（大気散乱＋生成した雲）」と「写真（パノラマ画像）を貼る」を切り替えられる
Texture2D g_SkyTex : register(t0);
Texture2D g_NoiseTex : register(t1); // 雲のノイズ用の乱数（R は G を (37, 17) ずらした値）
SamplerState g_Sampler : register(s0);
SamplerState g_NoiseSampler : register(s1); // 乱数テクスチャ用（繰り返し・線形補間）

cbuffer SkyBoxBuffer : register(b0)
{
    matrix wvp;
    float3 sunDir; // 地面から太陽へ向かう向き（3Dモデルの光と同じもの）
    float timeOfDay; // 0:昼 ～ 1:夜
    float brightness; // 空の明るさの倍率
    float haze; // もや（Mie 散乱）の濃さの倍率
    float useAtmosphere; // 1: 式で描く 0: 写真を貼る
    float exposure; // ポストプロセスの露出
    float toneMapCompensation; // 1: 後段のトーンマップを打ち消す 0: 打ち消さない
    float cloudCoverage; // 雲の量（0 で雲なし）
    float cloudScale; // 雲のノイズの細かさ（1km あたりの目の数。大きいほど雲が小さい）
    float cloudDensity; // 雲の濃さ（1km あたりの光の減り方）
    float3 cloudOffset; // 雲の模様のずらし量（風で流れる分と「別の雲にする」の分）
    float padding;
};

struct PS_INPUT
{
    float4 Pos : SV_POSITION;
    float3 WorldPos : TEXCOORD0; // 頂点のローカル座標（＝中心からの方向）
};

static const float PI = 3.14159265f;

// ---- 大気の定数（長さの単位は km。地球の実際の値に近いもの） ----
static const float EARTH_RADIUS = 6360.0f;
static const float ATMOSPHERE_RADIUS = 6420.0f;
static const float3 RAYLEIGH_BETA = float3(5.8e-3f, 13.5e-3f, 33.1e-3f); // 空気の散乱（波長が短い青ほど強い＝空が青い理由）
static const float MIE_BETA = 21e-3f; // もや・ちりの散乱（色によらないので白っぽい）
static const float RAYLEIGH_HEIGHT = 8.0f; // 空気の濃さが 1/e になる高さ
static const float MIE_HEIGHT = 1.2f; // もやの濃さが 1/e になる高さ（低い所に溜まる）
static const float MIE_G = 0.76f; // もやが光を前へ散らす強さ（太陽のまわりが明るくなる）
static const float SUN_INTENSITY = 20.0f; // 大気を照らす太陽の強さ
static const float SUN_DISC_INTENSITY = 30.0f; // 太陽そのものの明るさ（1 を大きく超えるので、ブルームで光る）
static const int VIEW_SAMPLES = 16; // 視線を区切る数
static const int LIGHT_SAMPLES = 8; // 各点から太陽までを区切る数

// ---- 雲の定数 ----
static const float CLOUD_BOTTOM = 1.5f; // 雲の層の底の高さ（km）
static const float CLOUD_TOP = 3.5f; // 雲の層のてっぺんの高さ（km）
static const int CLOUD_STEPS = 48; // 雲の層を進む歩数（重ければ 32 に下げる）
static const int CLOUD_LIGHT_STEPS = 5; // 各点から太陽の方へ進む歩数（雲の中の影）
static const float CLOUD_MAX_MARCH = 30.0f; // 雲の層を進む最大の距離（km。地平線方向で歩幅が伸びすぎないように）
static const float CLOUD_FADE_DISTANCE = 25.0f; // 遠い雲を空に溶かす距離の目安（km）
static const float3 CLOUD_AMBIENT = float3(0.15f, 0.19f, 0.27f); // 空から雲に当たる光
static const float NOISE_TEXTURE_SIZE = 256.0f;

// ---- 画面での見せ方 ----
static const float HORIZON_MIN_Y = 0.03f; // 空の色は、この高さ（約1.7°）より下を同じ色にする
static const float SHOULDER_START = 0.75f; // 画面の明るさがここを超えたら、白へなめらかに丸め始める
static const float SHOULDER_LIMIT = 0.95f; // 丸めた先の上限（1 に近いほど太陽のまわりが白く飛ぶ）

/**
 * 原点中心の球と光線の交点のうち、遠い方までの距離
 * 球の内側から出る光線なので、必ず前方に1つ当たる（当たらなければ -1）
 */
float RayToSphereFar(float3 origin, float3 dir, float radius)
{
    float b = dot(origin, dir);
    float c = dot(origin, origin) - radius * radius;
    float d = b * b - c;
    if (d < 0.0f)
        return -1.0f;
    return -b + sqrt(d);
}

/**
 * その方向から目に届く空の明るさ（線形）を、1回散乱の大気で求める
 * @param dir 視線の向き
 * @param sun 太陽の向き
 * @param viewTransmittance 視線方向の大気の透けやすさ（太陽の円盤の色に使う）
 */
float3 ComputeAtmosphere(float3 dir, float3 sun, out float3 viewTransmittance)
{
    const float3 origin = float3(0.0f, EARTH_RADIUS + 0.001f, 0.0f); // 地面から 1m の高さ
    const float rayLength = RayToSphereFar(origin, dir, ATMOSPHERE_RADIUS);

    float3 rayleighSum = 0.0f;
    float3 mieSum = 0.0f;
    float rayleighDepth = 0.0f; // 目からここまでの空気の量
    float mieDepth = 0.0f; // 目からここまでのもやの量

    [loop]
    for (int i = 0; i < VIEW_SAMPLES; ++i)
    {
        // 近くほど細かく区切る（空気は地面近くほど濃いので、等間隔だと地平線ぎわの色が黄色く乱れる）
        const float a0 = (float) i / VIEW_SAMPLES;
        const float a1 = (float) (i + 1) / VIEW_SAMPLES;
        const float am = (a0 + a1) * 0.5f;
        const float segment = rayLength * (a1 * a1 - a0 * a0);
        const float3 p = origin + dir * (rayLength * am * am);

        const float height = length(p) - EARTH_RADIUS;
        const float rayleighAmount = exp(-height / RAYLEIGH_HEIGHT) * segment;
        const float mieAmount = exp(-height / MIE_HEIGHT) * segment * haze;
        rayleighDepth += rayleighAmount;
        mieDepth += mieAmount;

        // この点から太陽までの空気の量（途中で地面に当たるなら、この点は地球の影に入っている）
        const float lightSegment = RayToSphereFar(p, sun, ATMOSPHERE_RADIUS) / LIGHT_SAMPLES;
        float rayleighLightDepth = 0.0f;
        float mieLightDepth = 0.0f;
        bool isInShadow = false;

        [loop]
        for (int j = 0; j < LIGHT_SAMPLES; ++j)
        {
            const float3 q = p + sun * (lightSegment * (j + 0.5f));
            const float lightHeight = length(q) - EARTH_RADIUS;
            if (lightHeight < 0.0f)
            {
                isInShadow = true;
                break;
            }
            rayleighLightDepth += exp(-lightHeight / RAYLEIGH_HEIGHT) * lightSegment;
            mieLightDepth += exp(-lightHeight / MIE_HEIGHT) * lightSegment * haze;
        }
        if (isInShadow)
            continue;

        // 太陽→この点→目 と通る間に、空気ともやで減った後の光の割合
        const float3 attenuation = exp(-(RAYLEIGH_BETA * (rayleighDepth + rayleighLightDepth)
                                       + MIE_BETA * 1.1f * (mieDepth + mieLightDepth)));
        rayleighSum += rayleighAmount * attenuation;
        mieSum += mieAmount * attenuation;
    }

    // 光を散らす向きの偏り（空気はほぼ均等、もやは前方＝太陽のまわりに強い）
    const float mu = dot(dir, sun);
    const float rayleighPhase = 3.0f / (16.0f * PI) * (1.0f + mu * mu);
    const float g2 = MIE_G * MIE_G;
    const float miePhase = 3.0f / (8.0f * PI) * ((1.0f - g2) * (1.0f + mu * mu))
                         / ((2.0f + g2) * pow(1.0f + g2 - 2.0f * MIE_G * mu, 1.5f));

    viewTransmittance = exp(-(RAYLEIGH_BETA * rayleighDepth + MIE_BETA * 1.1f * mieDepth));
    return SUN_INTENSITY * (rayleighSum * RAYLEIGH_BETA * rayleighPhase + mieSum * MIE_BETA * miePhase);
}

/**
 * 雲の高さから太陽の方を見た時の大気の透けやすさ（雲に当たる日の光の色。夕方は赤くなる）
 */
float3 SunTransmittance(float3 sun)
{
    const float3 origin = float3(0.0f, EARTH_RADIUS + CLOUD_BOTTOM, 0.0f);
    const float segment = RayToSphereFar(origin, sun, ATMOSPHERE_RADIUS) / LIGHT_SAMPLES;
    float rayleighDepth = 0.0f;
    float mieDepth = 0.0f;

    [loop]
    for (int j = 0; j < LIGHT_SAMPLES; ++j)
    {
        const float height = length(origin + sun * (segment * (j + 0.5f))) - EARTH_RADIUS;
        if (height < 0.0f)
            return 0.0f; // 太陽が地平線の下
        rayleighDepth += exp(-height / RAYLEIGH_HEIGHT) * segment;
        mieDepth += exp(-height / MIE_HEIGHT) * segment * haze;
    }
    return exp(-(RAYLEIGH_BETA * rayleighDepth + MIE_BETA * 1.1f * mieDepth));
}

/**
 * 3Dの値ノイズ（0〜1）
 * 2Dの乱数テクスチャを z ごとに (37, 17) ずらして読む。R には隣の z の値が入っているので、1回の読み込みで済む
 */
float ValueNoise3D(float3 x)
{
    const float3 p = floor(x);
    float3 f = frac(x);
    f = f * f * (3.0f - 2.0f * f);
    const float2 uv = (p.xy + float2(37.0f, 17.0f) * p.z) + f.xy;
    const float2 rg = g_NoiseTex.SampleLevel(g_NoiseSampler, (uv + 0.5f) / NOISE_TEXTURE_SIZE, 0).yx;
    return lerp(rg.x, rg.y, f.z);
}

/**
 * 細かさを倍々に変えて重ねたノイズ（0〜1）
 * @param octaves 重ねる数（多いほど細かい凹凸が出るが重い）
 */
float Fbm(float3 p, int octaves)
{
    float sum = 0.0f;
    float amplitude = 0.5f;
    float total = 0.0f;

    [loop]
    for (int i = 0; i < octaves; ++i)
    {
        sum += ValueNoise3D(p) * amplitude;
        total += amplitude;
        p *= 2.03f;
        amplitude *= 0.5f;
    }
    return sum / total;
}

/**
 * 雲の濃さ（1km あたりの光の減り方。0 なら雲がない）
 * @param p 地球の中心を原点にした位置（km）
 * @param isForLight 太陽の方へ進む影の計算用か（細かい凹凸を省いて軽くする）
 */
float CloudDensity(float3 p, bool isForLight)
{
    const float height = length(p) - EARTH_RADIUS;
    const float h01 = (height - CLOUD_BOTTOM) / (CLOUD_TOP - CLOUD_BOTTOM);
    if (h01 <= 0.0f || h01 >= 1.0f)
        return 0.0f;

    // 底は平らに、上は丸く細るように、高さで濃さを絞る（積雲の形）
    const float heightShape = saturate(h01 / 0.12f) * saturate((1.0f - h01) / 0.6f);

    // 大きな形：ノイズのうち「量」を超えた所だけを雲にする（地表からの座標にして小数の精度を保つ）
    const float3 local = float3(p.x, height, p.z);
    const float3 q = local * cloudScale + cloudOffset;
    const float baseNoise = Fbm(q * float3(1.0f, 1.6f, 1.0f), isForLight ? 3 : 4);
    float density = saturate((baseNoise - (1.0f - cloudCoverage)) / max(cloudCoverage, 0.01f)) * heightShape;
    if (density <= 0.0f)
        return 0.0f;

    // 縁を細かいノイズで削って、もこもこさせる
    if (!isForLight)
    {
        const float detail = Fbm(q * 6.0f, 2);
        density = saturate(density - (1.0f - density) * detail * 0.45f);
    }
    return density * cloudDensity;
}

/// 光が散る向きの偏り（g が正なら前へ、負なら後ろへ強く散る）
float HenyeyGreenstein(float g, float mu)
{
    const float g2 = g * g;
    return (1.0f - g2) / (4.0f * PI * pow(1.0f + g2 - 2.0f * g * mu, 1.5f));
}

/// 画素ごとに決まった 0〜1 の乱数
float PixelJitter(float2 pixel)
{
    return frac(sin(dot(pixel, float2(12.9898f, 78.233f))) * 43758.5453f);
}

/**
 * 雲の層を視線に沿って進み、雲の明るさ（線形）と、雲の後ろの空が透ける割合を求める
 * @param dir 視線の向き（地平線で止めていない、本当の向き）
 * @param sun 太陽の向き
 * @param jitter 0〜1 の乱数（歩き始めを画素ごとにずらして、横縞を消す）
 * @param transmittance 雲の後ろの空が透ける割合
 */
float3 MarchClouds(float3 dir, float3 sun, float jitter, out float transmittance)
{
    transmittance = 1.0f;
    if (cloudCoverage <= 0.0f || dir.y <= 0.01f)
        return 0.0f;

    const float3 origin = float3(0.0f, EARTH_RADIUS + 0.001f, 0.0f);
    const float start = RayToSphereFar(origin, dir, EARTH_RADIUS + CLOUD_BOTTOM);
    const float end = min(RayToSphereFar(origin, dir, EARTH_RADIUS + CLOUD_TOP), start + CLOUD_MAX_MARCH);
    const float stepLength = (end - start) / CLOUD_STEPS;

    // 前へ強く散る（太陽側で縁が光る）＋少しだけ後ろへも散る
    const float mu = dot(dir, sun);
    const float phase = 0.7f * HenyeyGreenstein(0.8f, mu) + 0.3f * HenyeyGreenstein(-0.2f, mu);
    const float3 sunLight = SUN_INTENSITY * 0.12f * SunTransmittance(sun);

    float T = 1.0f;
    float3 light = 0.0f;

    [loop]
    for (int i = 0; i < CLOUD_STEPS && T > 0.01f; ++i)
    {
        const float3 p = origin + dir * (start + stepLength * (i + jitter));
        const float sigma = CloudDensity(p, false);
        if (sigma <= 0.0f)
            continue;

        // 太陽の方へ少しずつ歩幅を広げて進み、そこまでの雲の厚さを測る（厚いほど暗い＝雲の下側の陰）
        float opticalDepth = 0.0f;
        float lightStep = 0.12f;
        float lightDistance = 0.0f;

        [loop]
        for (int j = 0; j < CLOUD_LIGHT_STEPS; ++j)
        {
            opticalDepth += CloudDensity(p + sun * (lightDistance + lightStep * 0.5f), true) * lightStep;
            lightDistance += lightStep;
            lightStep *= 1.6f;
        }

        // 光の減り方（Beer）と、雲の縁が少し暗く見える効果（powder）
        const float beer = exp(-opticalDepth);
        const float powder = 1.0f - exp(-2.0f * opticalDepth);
        const float sunVisibility = beer * lerp(1.0f, powder, 0.5f) * 2.0f;

        // 雲の上の方ほど空からの光を多く受ける
        const float h01 = (length(p) - EARTH_RADIUS - CLOUD_BOTTOM) / (CLOUD_TOP - CLOUD_BOTTOM);
        const float3 scattered = sunLight * phase * (4.0f * PI) * sunVisibility * 0.35f
                               + CLOUD_AMBIENT * (0.6f + 0.8f * h01);

        const float stepTransmittance = exp(-sigma * stepLength);
        light += T * scattered * (1.0f - stepTransmittance);
        T *= stepTransmittance;
    }

    // 遠い雲ほど空に溶かす（地平線ぎわの引き伸ばしとちらつきを隠す）
    const float fade = exp(-start / CLOUD_FADE_DISTANCE);
    transmittance = 1.0f - (1.0f - T) * fade;
    return light * fade;
}

/**
 * start までは元の値のまま、そこから上は limit に向かってなめらかに近づける
 * （start で傾きが 1 のまま繋がるので、境目に段差ができない）
 */
float3 SoftShoulder(float3 x, float start, float limit)
{
    float range = max(limit - start, 0.001f);
    return min(x, start) + range * (1.0f - exp(-max(x - start, 0.0f) / range));
}

/**
 * PS_Composite の ACESFilmic の逆関数
 * y = x(ax+b) / (x(cx+d)+e) を x について解く（2次方程式の正の解）
 */
float3 InverseACESFilmic(float3 y)
{
    const float a = 2.51f;
    const float b = 0.03f;
    const float c = 2.43f;
    const float d = 0.59f;
    const float e = 0.14f;

    float3 qa = a - c * y;
    float3 qb = b - d * y;
    float3 qc = -e * y;
    return (-qb + sqrt(qb * qb - 4.0f * qa * qc)) / (2.0f * qa);
}

float4 PS_main(PS_INPUT input) : SV_Target
{
    const float3 dir = normalize(input.WorldPos);

    // 画面に出したい色（ガンマ空間）を作る
    float3 color;
    if (useAtmosphere < 0.5f)
    {
        // 写真のパノラマ（比べる用）
        float2 uv;
        uv.x = atan2(dir.z, dir.x) / (2.0f * PI) + 0.5f;
        uv.y = asin(-dir.y) / PI + 0.5f;
        color = g_SkyTex.SampleLevel(g_Sampler, uv, 0).rgb;
    }
    else
    {
        // 地平線ぎわより下は同じ色で埋める（コースの地面が途切れた先も空が続いて見えるように）
        float3 skyDir = dir;
        skyDir.y = max(skyDir.y, HORIZON_MIN_Y);
        skyDir = normalize(skyDir);

        const float3 sun = normalize(sunDir);
        float3 viewTransmittance;
        float3 radiance = ComputeAtmosphere(skyDir, sun, viewTransmittance);

        // 太陽の円盤（夕方は視線方向の大気で青が抜けて、自然に赤くなる）
        const float sunDisc = smoothstep(cos(0.016f), cos(0.013f), dot(skyDir, sun));
        radiance += sunDisc * SUN_DISC_INTENSITY * viewTransmittance;

        // 雲を重ねる（雲には地平線で止めていない本当の向きを使う。止めた向きを使うと縦の筋になる）
        float cloudTransmittance;
        const float3 cloudLight = MarchClouds(dir, sun, PixelJitter(input.Pos.xy), cloudTransmittance);
        radiance = radiance * cloudTransmittance + cloudLight;

        // 夜は暗くする（今の時間帯は昼と夜の見た目を補間する方式なので、それに合わせて落とす）
        radiance *= brightness * lerp(1.0f, 0.03f, saturate(timeOfDay));

        // エンジンは色をガンマ空間で扱っているので、線形の明るさをガンマに直す
        color = pow(max(radiance, 0.0f), 1.0f / 2.2f);
    }

    // 後段の露出と ACES トーンマップを先に打ち消し、ここで作った色のまま画面に出す
    // （打ち消さないと ACES で青が白っぽく褪せる。明るい所は白の手前でなめらかに丸めてから打ち消す）
    if (toneMapCompensation > 0.5f)
    {
        color = InverseACESFilmic(SoftShoulder(color, SHOULDER_START, SHOULDER_LIMIT)) / exposure;
    }

    return float4(color, 1.0f);
}