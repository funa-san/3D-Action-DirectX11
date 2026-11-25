#include "Game/UI/SpeedMeterHud.h"

#include <algorithm>
#include <cmath>

namespace
{
    // スピードメーターの画像から測った角度（画面の右を 0°、時計回りが +。画像を描き直したらここも測り直す）
    constexpr float METER_ZERO_DEG = 45.0f;       ///< 0 km/h の目盛り（右下）
    constexpr float METER_SWEEP_DEG = 270.0f;     ///< 0 から 220 km/h までに回る角度（時計回り。20km/h ごとに約 24.5°）
    constexpr float NEEDLE_IMAGE_DEG = 35.94f;    ///< 針の画像がそのままで指している向き
    constexpr float METER_RED_ZONE_KMH = 180.0f;  ///< 文字盤の赤い帯が始まる速さ（数字もここから赤くする）
    constexpr HudRgb METER_RED = { 1.0f, 0.16f, 0.16f }; ///< 文字盤の赤（180〜220 の数字）に合わせた赤
}

void SpeedMeterHud::Init(ID3D11Device* device)
{
    // 丸いスピードメーター。元の 1024px を 512px に縮めてある（SpriteBatch はミップマップ無しで縮めると細い目盛りがちらつくため）
    m_dial = std::make_unique<Sprite2D>();
    m_dial->Load(device, "Asset/Texture/UI2/ui2_meter_dial.png");
    m_dial->SetOriginCenter();
    m_needle = std::make_unique<Sprite2D>();
    m_needle->Load(device, "Asset/Texture/UI2/ui2_meter_needle.png");
    m_needle->SetOriginCenter(); // 針の軸は画像の真ん中
}

void SpeedMeterHud::SetTargetSpeed(float speedKmH)
{
    m_targetKmH = std::clamp(speedKmH, 0.0f, SPEED_MAX_KMH);
}

void SpeedMeterHud::Update(float dt, const GameSceneUILayout& layout)
{
    // 針は今の速さへ指数的に近づける（フレームの長さが変わっても同じ速さで追いつく）。
    // 速さは 1 フレームごとに細かく揺れるので、そのまま針に出すと震えて見える
    const float target = m_isPreview ? m_previewKmH : m_targetKmH;
    const float smoothSec = layout.meterNeedleSmoothSec;
    const float follow = (smoothSec > 0.0f) ? 1.0f - std::exp(-dt / smoothSec) : 1.0f;
    m_needleKmH += (target - m_needleKmH) * follow;

    // 数字も針と同じ値から出す（針と数字が食い違わないように）
    m_shownKmH = std::clamp(static_cast<int>(std::lround(m_needleKmH)), 0, static_cast<int>(SPEED_MAX_KMH));
}

void SpeedMeterHud::Draw(HudPainter& painter, const GameSceneUILayout& layout)
{
    Sprite2D* digitsSprite = painter.SpeedDigits();
    if (!m_dial || !m_needle || !digitsSprite) return;

    const float cx = layout.meterPos.x;
    const float cy = layout.meterPos.y;
    const float meterS = layout.meterScale;

    // 1. 文字盤（原点は画像の中心）
    m_dial->SetRotation(0.0f);
    HudPainter::DrawTinted(m_dial.get(), cx, cy, meterS, meterS, 1.0f, 1.0f, 1.0f, 1.0f);

    // 2. 真ん中の下の数字。いつも3桁分の場所を取り、上の桁の 0 は薄く出す
    //    （桁が増えるたびに数字が横へずれると、走っている間に目で追えないため）
    const bool isRedZone = (m_needleKmH >= METER_RED_ZONE_KMH);
    const HudRgb digitColor = isRedZone ? METER_RED : HudRgb{ 1.0f, 1.0f, 1.0f };
    const float digitS = meterS * layout.meterDigitScale;
    const float cellW = (digitsSprite->GetWidth() / 10.0f) * digitS; // 速度の数字は横に10マス
    const float cellH = digitsSprite->GetHeight() * digitS;
    const float advance = cellW * layout.meterDigitAdvance;
    const float digitsW = advance * 2.0f + cellW;
    const float digitsLeft = cx + layout.meterDigitOffset.x * meterS - digitsW * 0.5f;
    const float digitsTop = cy + layout.meterDigitOffset.y * meterS - cellH * 0.5f;

    const int speed = m_shownKmH;
    const int digits[3] = { (speed / 100) % 10, (speed / 10) % 10, speed % 10 };
    for (int i = 0; i < 3; ++i)
    {
        const bool isLeadingZero = (i == 0 && speed < 100) || (i == 1 && speed < 10);
        HudPainter::SetSpeedDigit(digitsSprite, digits[i]);
        HudPainter::DrawTinted(digitsSprite, digitsLeft + i * advance, digitsTop, digitS, digitS,
            digitColor.r, digitColor.g, digitColor.b, isLeadingZero ? 0.15f : 1.0f);
    }

    // 3. 「km/h」（文字盤にあった灰色の字は、数字と重なるので画像から消して、ここで数字の下に描く）
    if (Sprite2D* labels = painter.Labels())
    {
        const float unitS = meterS * layout.meterUnitScale;
        const float rowW = labels->GetWidth() * unitS;
        const float rowH = (labels->GetHeight() / 3.0f) * unitS; // 縦に3つ（LAP / km/h / YOU）の1段
        labels->SetVerticalFrame(static_cast<int>(HudLabel::KmH), 3);
        HudPainter::DrawTinted(labels,
            cx + layout.meterUnitOffset.x * meterS - rowW * 0.5f,
            cy + layout.meterUnitOffset.y * meterS - rowH * 0.5f,
            unitS, unitS, 1.0f, 1.0f, 1.0f, 0.6f);
    }

    // 4. 針（いちばん上。0km/h の目盛りから時計回りに回す。画像の針はもともと少し傾いているので、その分を引く）
    const float rate = std::clamp(m_needleKmH / SPEED_MAX_KMH, 0.0f, 1.0f);
    const float needleDeg = METER_ZERO_DEG + rate * METER_SWEEP_DEG - NEEDLE_IMAGE_DEG;
    m_needle->SetRotation(DirectX::XMConvertToRadians(needleDeg));
    HudPainter::DrawTinted(m_needle.get(), cx, cy, meterS, meterS, 1.0f, 1.0f, 1.0f, 1.0f);
}
