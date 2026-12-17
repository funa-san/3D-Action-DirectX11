#include "Game/UI/StandingsHud.h"

#include <algorithm>
#include <cmath>
#include <string>

namespace
{
    constexpr float DELAY_FAIR_MS = 100.0f;   ///< 遅れがこれを超えたら黄
    constexpr float DELAY_BAD_MS = 200.0f;    ///< 遅れがこれを超えたら赤
    constexpr float LOSS_SHOW_PERCENT = 1.0f; ///< ロスがこれ以上の時だけ出す
    constexpr float LOSS_BAD_PERCENT = 10.0f; ///< ロスがこれ以上なら赤（未満は黄）
}

void StandingsHud::SetRows(const std::array<StandingRow, MAX_RACE_PLAYERS>& rowsInOrder, int count)
{
    m_rows = rowsInOrder;
    m_count = std::clamp(count, 0, 4);
}

void StandingsHud::Draw(HudPainter& painter, const GameSceneUILayout& layout) const
{
    Sprite2D* plate = painter.Plate();
    Sprite2D* digits = painter.SpeedDigits();
    Sprite2D* chips = painter.PlayerChips();

    // 1人（ソロ）なら出さない
    if (m_count < 2 || !plate || !digits || !chips) return;

    for (int i = 0; i < m_count; ++i)
    {
        const StandingRow& row = m_rows[i];
        const int slot = std::clamp(row.slot, 0, 3);
        const bool isMe = row.isMe;

        // 下の行ほど少し右へずらして、斜めの流れにする
        const float x = layout.standingsPos.x + i * layout.standingsRowShift;
        const float y = layout.standingsPos.y + i * layout.standingsRowSpacing;

        // 自分の行だけ白い板
        if (isMe)
        {
            HudPainter::DrawTinted(plate, x, y, layout.standingsPlateScale.x, layout.standingsPlateScale.y, 0.96f, 0.96f, 0.97f, 1.0f);
        }
        else
        {
            HudPainter::DrawTinted(plate, x, y, layout.standingsPlateScale.x, layout.standingsPlateScale.y,
                HudColors::PLATE.r, HudColors::PLATE.g, HudColors::PLATE.b, layout.plateAlpha);
        }

        // 中身はどれも板の縦の真ん中にそろえる（板の高さを変えても、はみ出したりずれたりしない）
        const float centerY = y + plate->GetHeight() * layout.standingsPlateScale.y * 0.5f;

        // 順位の数字（速度の数字の画像を使い回し、順位の色を掛ける。白い板の上では黒）
        const HudRgb c = isMe ? HudColors::INK : HudColors::RANK[i];
        const float digitS = layout.standingsDigitScale;
        const float digitH = digits->GetHeight() * digitS;
        HudPainter::SetSpeedDigit(digits, i + 1);
        HudPainter::DrawTinted(digits, x + 16.0f, centerY - digitH * 0.5f, digitS, digitS, c.r, c.g, c.b, 1.0f);

        // P の札（1マスは画像の高さの 1/4）
        const float chipS = layout.standingsChipScale;
        const float chipX = x + 16.0f + (digits->GetWidth() / 10.0f) * digitS + 4.0f; // 数字1マスの右（速度の数字は横に10マス）
        HudPainter::SetPlayerChip(chips, slot);
        HudPainter::DrawTinted(chips, chipX, centerY - chips->GetHeight() * 0.25f * chipS * 0.5f, chipS, chipS, 1.0f, 1.0f, 1.0f, 1.0f);

        const float afterChipX = chipX + chips->GetWidth() * chipS + 8.0f;
        const float nameScale = layout.standingsTextScale * 1.2f;
        const float nameY = centerY - UI2Text::WORD_ROW_HEIGHT * nameScale * 0.5f;
        if (isMe && row.botNumber > 0)
        {
            // bot の視点では、自分の行は bot（BOT 1 など）
            const UI2Text::Color ink = { HudColors::INK.r, HudColors::INK.g, HudColors::INK.b, 1.0f };
            const float w = painter.Text().DrawWord(UI2Text::Word::Bot, afterChipX, nameY, nameScale, ink);
            painter.Text().DrawNumberInline(std::to_string(row.botNumber), afterChipX + w, nameY, nameScale, ink);
        }
        else if (isMe)
        {
            painter.Text().DrawWord(UI2Text::Word::You, afterChipX, nameY,
                nameScale, { HudColors::INK.r, HudColors::INK.g, HudColors::INK.b, 1.0f });
        }
        else if (row.isLocalPlayer)
        {
            // bot の視点での、この PC で遊んでいる人の行（回線の様子は測っていないので、YOU と出す）
            painter.Text().DrawWord(UI2Text::Word::You, afterChipX, nameY, nameScale, HudColors::GOOD);
        }
        else
        {
            DrawLinkStats(painter, layout, row, x + layout.standingsLinkX, centerY);
        }
    }
}

void StandingsHud::DrawLinkStats(HudPainter& painter, const GameSceneUILayout& layout, const StandingRow& row, float x, float centerY)
{
    UI2Text& text = painter.Text();
    const float s = layout.standingsTextScale;
    const float digitY = centerY - UI2Text::DIGIT_CELL_HEIGHT * s * 0.5f;                // 数字の上端（縦の真ん中を行にそろえる）
    const float wordY = digitY + (UI2Text::DIGIT_CELL_HEIGHT - UI2Text::WORD_ROW_HEIGHT) * s - 2.0f; // 小さな字を数字の下にそろえる

    // しばらく何も届いていない時は、数字の代わりに「通信なし」
    if (row.isTimeout)
    {
        text.DrawWord(UI2Text::Word::NoSignal, x, wordY, s * 1.1f, HudColors::BAD);
        return;
    }

    // 遅れ（時計が合うまでは測れないので「--」）
    float cursor = x;
    if (row.link.hasDelay)
    {
        const float delay = row.link.delayMs;
        const UI2Text::Color& c = (delay > DELAY_BAD_MS) ? HudColors::BAD : (delay > DELAY_FAIR_MS) ? HudColors::FAIR : HudColors::GOOD;
        cursor += text.DrawNumber(std::to_string(static_cast<int>(std::lround(delay))), cursor, digitY, s, c);
        cursor += text.DrawWord(UI2Text::Word::Ms, cursor, wordY, s, HudColors::DIM);
    }
    else
    {
        cursor += text.DrawNumber("--", cursor, digitY, s, HudColors::DIM);
        cursor += text.DrawWord(UI2Text::Word::Ms, cursor, wordY, s, HudColors::DIM);
    }

    // ロス（落ちている時だけ出す。出ていなければ回線は良い）
    if (row.link.lossPercent >= LOSS_SHOW_PERCENT)
    {
        cursor += 10.0f * s;
        const UI2Text::Color& c = (row.link.lossPercent >= LOSS_BAD_PERCENT) ? HudColors::BAD : HudColors::FAIR;
        cursor += text.DrawWord(UI2Text::Word::Loss, cursor, wordY, s, HudColors::DIM);
        cursor += text.DrawNumber(std::to_string(static_cast<int>(std::lround(row.link.lossPercent))), cursor, digitY, s, c);
        text.DrawWord(UI2Text::Word::Percent, cursor, wordY, s, c);
    }
}
