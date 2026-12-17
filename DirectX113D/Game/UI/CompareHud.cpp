#include "Game/UI/CompareHud.h"

#include <algorithm>
#include <cstdio>

void CompareHud::Draw(HudPainter& painter, const GameSceneUILayout& layout) const
{
    Sprite2D* plate = painter.Plate();
    if (!m_view.isVisible || !plate) return;

    UI2Text& text = painter.Text();

    // 1行目：今の方式。左から手当てが少ない順（1〜4 のキーと同じ並び）
    UI2Text::Word modeWord = UI2Text::Word::PredictPhysics;
    switch (m_view.mode)
    {
    case RemotePrediction::Mode::None:      modeWord = UI2Text::Word::PredictNone; break;
    case RemotePrediction::Mode::Linear:    modeWord = UI2Text::Word::PredictLinear; break;
    case RemotePrediction::Mode::ArcCourse: modeWord = UI2Text::Word::PredictArc; break;
    case RemotePrediction::Mode::Physics:   modeWord = UI2Text::Word::PredictPhysics; break;
    }

    // 2行目：本当の位置とのずれ（車の何台分か）。1台分を超えると、ぶつかったかどうかが2人の画面で食い違う
    constexpr float GAP_FAIR_CARS = 0.3f; ///< これ以上なら黄
    constexpr float GAP_BAD_CARS = 1.0f;  ///< これ以上なら赤
    char gapText[16] = "--";
    UI2Text::Color gapColor = HudColors::DIM;
    if (m_view.hasGap)
    {
        std::snprintf(gapText, sizeof(gapText), "%.1f", m_view.gapCars);
        gapColor = (m_view.gapCars >= GAP_BAD_CARS) ? HudColors::BAD : (m_view.gapCars >= GAP_FAIR_CARS) ? HudColors::FAIR : HudColors::GOOD;
    }

    const float s1 = layout.compareScale;
    const float s2 = s1 * 0.8f;
    const float s3 = s1 * 0.6f;
    constexpr float NUMBER_RATIO = 0.75f; // 数字は少し大きめにして、まずそこに目が行くようにする
    constexpr float GAP_SPACE = 8.0f;

    const float line1W = text.GetWordWidth(modeWord, s1);
    const float line2W = text.GetWordWidth(UI2Text::Word::TrueGap, s2) + GAP_SPACE
        + text.GetNumberInlineWidth(gapText, s2, NUMBER_RATIO)
        + text.GetWordWidth(UI2Text::Word::CarLengths, s2);
    const float line3W = text.GetWordWidth(UI2Text::Word::TrueCarHint, s3);

    const float row1H = UI2Text::WORD_ROW_HEIGHT * s1;
    const float row2H = UI2Text::WORD_ROW_HEIGHT * s2;
    const float row3H = UI2Text::WORD_ROW_HEIGHT * s3;
    constexpr float PADDING_X = 40.0f; // 板の両端は斜めなので、文字が角にかからないように広めに空ける
    constexpr float PADDING_Y = 6.0f;

    const float plateW = (std::max)({ line1W, line2W, line3W }) + PADDING_X * 2.0f;
    const float plateH = row1H + row2H + row3H + PADDING_Y * 2.0f;
    const float left = layout.comparePos.x - plateW * 0.5f;
    const float top = layout.comparePos.y;

    HudPainter::DrawTinted(plate, left, top, plateW / plate->GetWidth(), plateH / plate->GetHeight(),
        HudColors::PLATE.r, HudColors::PLATE.g, HudColors::PLATE.b, layout.plateAlpha);

    // どの行も真ん中にそろえる
    const float centerX = layout.comparePos.x;
    float y = top + PADDING_Y;
    text.DrawWord(modeWord, centerX - line1W * 0.5f, y, s1, {});
    y += row1H;

    float cursor = centerX - line2W * 0.5f;
    cursor += text.DrawWord(UI2Text::Word::TrueGap, cursor, y, s2, HudColors::DIM);
    cursor += GAP_SPACE;
    cursor += text.DrawNumberInline(gapText, cursor, y, s2, gapColor, NUMBER_RATIO);
    text.DrawWord(UI2Text::Word::CarLengths, cursor, y, s2, HudColors::DIM);
    y += row2H;

    text.DrawWord(UI2Text::Word::TrueCarHint, centerX - line3W * 0.5f, y, s3, HudColors::DIM);
}
