#include "Game/UI/NameTagHud.h"

#include <algorithm>
#include <string>

namespace
{
    constexpr float CHIP_HEIGHT = 30.0f;     ///< P の札の高さ（いちばん大きい時）
    constexpr float NAME_SCALE = 0.46f;      ///< 名前の大きさ（ことばの1行は 64 ピクセル）
    constexpr float GAP = 6.0f;              ///< 札と名前の間
    constexpr float PADDING = 5.0f;          ///< 黒い板の余白
    constexpr float LIFT = 6.0f;             ///< 車の上の点から、札の下までの隙間
    constexpr float PLATE_ALPHA = 0.6f;      ///< 黒い板の濃さ（後ろのコースを少し透かす）
    constexpr float WHITE_SIZE = 8.0f;       ///< 白い四角の画像の大きさ
}

void NameTagHud::Draw(HudPainter& painter) const
{
    Sprite2D* chips = painter.PlayerChips();
    Sprite2D* white = painter.White();
    if (m_tags.empty() || !chips || !white) return;

    // 遠い（小さい）札から描く。近い車の札が上に重なる
    std::vector<CarNameTag> tags = m_tags;
    std::sort(tags.begin(), tags.end(), [](const CarNameTag& a, const CarNameTag& b) { return a.scale < b.scale; });

    UI2Text& text = painter.Text();
    const UI2Text::Color nameColor = { 1.0f, 1.0f, 1.0f, 1.0f };
    const float chipCellHeight = chips->GetHeight() * 0.25f; // P の札の画像は縦に4つ

    for (const CarNameTag& tag : tags)
    {
        const float s = tag.scale;
        const float chipS = (chipCellHeight > 0.0f) ? CHIP_HEIGHT * s / chipCellHeight : 0.0f;
        const float chipW = chips->GetWidth() * chipS;
        const float chipH = CHIP_HEIGHT * s;
        const float nameS = NAME_SCALE * s;
        const float nameH = UI2Text::WORD_ROW_HEIGHT * nameS;

        // 名前の幅（ほかの PC の人は P の札だけ）
        const std::string number = std::to_string(tag.botNumber);
        float nameW = 0.0f;
        if (tag.isYou) nameW = text.GetWordWidth(UI2Text::Word::You, nameS);
        else if (tag.botNumber > 0) nameW = text.GetWordWidth(UI2Text::Word::Bot, nameS) + text.GetNumberInlineWidth(number, nameS);

        const float contentW = chipW + ((nameW > 0.0f) ? GAP * s + nameW : 0.0f);
        const float contentH = (std::max)(chipH, nameH);
        const float pad = PADDING * s;
        const float plateW = contentW + pad * 2.0f;
        const float plateH = contentH + pad * 2.0f;
        const float left = tag.x - plateW * 0.5f;
        const float top = tag.y - LIFT * s - plateH;

        // 黒い板 → P の札 → 名前
        HudPainter::DrawTinted(white, left, top, plateW / WHITE_SIZE, plateH / WHITE_SIZE,
            HudColors::PLATE.r, HudColors::PLATE.g, HudColors::PLATE.b, PLATE_ALPHA);

        const float centerY = top + plateH * 0.5f;
        float cursor = left + pad;
        HudPainter::SetPlayerChip(chips, tag.slot);
        HudPainter::DrawTinted(chips, cursor, centerY - chipH * 0.5f, chipS, chipS, 1.0f, 1.0f, 1.0f, 1.0f);
        cursor += chipW + GAP * s;

        const float nameY = centerY - nameH * 0.5f;
        if (tag.isYou)
        {
            text.DrawWord(UI2Text::Word::You, cursor, nameY, nameS, nameColor);
        }
        else if (tag.botNumber > 0)
        {
            cursor += text.DrawWord(UI2Text::Word::Bot, cursor, nameY, nameS, nameColor);
            text.DrawNumberInline(number, cursor, nameY, nameS, nameColor);
        }
    }
}
