#include "Game/UI/ItemHud.h"

#include <algorithm>

void ItemHud::Init(ID3D11Device* device)
{
    m_icons = std::make_unique<Sprite2D>();
    m_icons->Load(device, "Asset/Texture/UI2/ui2_item_icons.png");
}

void ItemHud::Draw(HudPainter& painter, const GameSceneUILayout& layout)
{
    Sprite2D* plate = painter.Plate();
    Sprite2D* chips = painter.PlayerChips();
    Sprite2D* white = painter.White();
    UI2Text& text = painter.Text();
    if (!m_isVisible || !plate || !m_icons || !chips) return;

    const float x = layout.itemPos.x;
    const float y = layout.itemPos.y;
    const float plateH = plate->GetHeight() * layout.itemPlateScale.y;

    // 「届いた順なら○P、触った時刻で○P の勝ち」（アイテムの板の上に、短い間だけ）
    if (m_itemNotice)
    {
        const float s = layout.itemTextScale * 0.8f;
        const float nx = x + layout.itemNoticeOffset.x;
        const float ny = y + layout.itemNoticeOffset.y;
        const float rowH = UI2Text::WORD_ROW_HEIGHT * s;
        const float chipS = 0.5f;
        const float chipW = (chips->GetWidth() * chipS);
        const float chipH = (chips->GetHeight() / 4.0f) * chipS;

        const float width = 36.0f
            + text.GetWordWidth(UI2Text::Word::NoticeArrived, s) + chipW
            + text.GetWordWidth(UI2Text::Word::NoticeTouched, s) + chipW
            + text.GetWordWidth(UI2Text::Word::NoticeWins, s);
        const float plateH2 = rowH + 14.0f;
        HudPainter::DrawTinted(plate, nx, ny, width / plate->GetWidth(), plateH2 / plate->GetHeight(),
            HudColors::PLATE.r, HudColors::PLATE.g, HudColors::PLATE.b, layout.plateAlpha);

        const float ty = ny + 7.0f;
        const float chipY = ny + (plateH2 - chipH) * 0.5f;
        float cursor = nx + 18.0f;
        cursor += text.DrawWord(UI2Text::Word::NoticeArrived, cursor, ty, s, {});
        HudPainter::SetPlayerChip(chips, std::clamp(m_itemNotice->firstArrivedSlot - 1, 0, 3));
        HudPainter::DrawTinted(chips, cursor, chipY, chipS, chipS, 1.0f, 1.0f, 1.0f, 1.0f);
        cursor += chipW;
        cursor += text.DrawWord(UI2Text::Word::NoticeTouched, cursor, ty, s, {});
        HudPainter::SetPlayerChip(chips, std::clamp(m_itemNotice->winnerSlot - 1, 0, 3));
        HudPainter::DrawTinted(chips, cursor, chipY, chipS, chipS, 1.0f, 1.0f, 1.0f, 1.0f);
        cursor += chipW;
        text.DrawWord(UI2Text::Word::NoticeWins, cursor, ty, s, HudColors::FAIR);
    }

    // 「スピン！」「○P がスピン！」（取り合いのお知らせが出ていれば、その上に重ねずに出す）
    if (m_oilNotice)
    {
        const float s = layout.itemTextScale * 0.9f;
        const float rowH = UI2Text::WORD_ROW_HEIGHT * s;
        const float plateH2 = rowH + 14.0f;
        const float nx = x + layout.itemNoticeOffset.x;
        const float ny = y + layout.itemNoticeOffset.y - (m_itemNotice ? plateH2 + 8.0f : 0.0f);
        const bool isMe = (m_oilNotice->victimSlot <= 0);
        const float chipS = 0.5f;
        const float chipW = chips->GetWidth() * chipS;
        const float chipH = (chips->GetHeight() / 4.0f) * chipS;

        const UI2Text::Word word = isMe ? UI2Text::Word::Spin : UI2Text::Word::SpinOther;
        const float width = 36.0f + (isMe ? 0.0f : chipW) + text.GetWordWidth(word, s);
        HudPainter::DrawTinted(plate, nx, ny, width / plate->GetWidth(), plateH2 / plate->GetHeight(),
            HudColors::PLATE.r, HudColors::PLATE.g, HudColors::PLATE.b, layout.plateAlpha);

        float cursor = nx + 18.0f;
        if (!isMe)
        {
            // 自分のオイルで、ほかの人が滑った
            HudPainter::SetPlayerChip(chips, std::clamp(m_oilNotice->victimSlot - 1, 0, 3));
            HudPainter::DrawTinted(chips, cursor, ny + (plateH2 - chipH) * 0.5f, chipS, chipS, 1.0f, 1.0f, 1.0f, 1.0f);
            cursor += chipW;
        }
        text.DrawWord(word, cursor, ny + 7.0f, s, isMe ? HudColors::BAD : HudColors::OIL);
    }

    // 黒い板
    HudPainter::DrawTinted(plate, x, y, layout.itemPlateScale.x, layout.itemPlateScale.y,
        HudColors::PLATE.r, HudColors::PLATE.g, HudColors::PLATE.b, layout.plateAlpha);

    // 何を出すか（ダッシュ中は持ち物より優先）
    enum Icon { None = 0, Question = 1, Dash = 2, Oil = 3 };
    Icon icon = Question;
    UI2Text::Word title = UI2Text::Word::ItemNone;
    std::optional<UI2Text::Word> sub;
    UI2Text::Color titleColor{};
    UI2Text::Color iconColor = { 1.0f, 1.0f, 1.0f, 0.3f };
    bool showGauge = false;

    if (m_item.isBoosting)
    {
        icon = Dash; title = UI2Text::Word::ItemBoosting; titleColor = HudColors::FAIR; iconColor = HudColors::FAIR;
    }
    else
    {
        switch (m_item.state)
        {
        case ItemSlotState::Empty:
            // 説明（「箱に触れると取れる」）は出さない。名前だけ
            break;
        case ItemSlotState::Picking:
            // 結果が早く届いても、ゲージは決まった時間だけ見せる（回線の速さが見た目に出ないように）
            title = UI2Text::Word::ItemPicking; iconColor = { 1.0f, 1.0f, 1.0f, 0.6f }; showGauge = true;
            break;
        case ItemSlotState::Holding:
            if (m_item.kind == ItemKind::Oil)
            {
                icon = Oil; title = UI2Text::Word::ItemOil; sub = UI2Text::Word::ItemUse; titleColor = HudColors::OIL; iconColor = HudColors::OIL;
            }
            else
            {
                icon = Dash; title = UI2Text::Word::ItemDash; sub = UI2Text::Word::ItemUse; titleColor = HudColors::FAIR; iconColor = HudColors::FAIR;
            }
            break;
        case ItemSlotState::Lost:
            title = UI2Text::Word::ItemLost; titleColor = HudColors::BAD; iconColor = HudColors::BAD;
            break;
        }
    }

    // 斜めの枠と、中の印（枠・？・ダッシュは横に並んだ 1マスずつ）
    const float cell = m_icons->GetHeight();
    const float iconS = layout.itemIconScale;
    const float iconX = x + 22.0f;
    const float iconY = y + (plateH - cell * iconS) * 0.5f;
    m_icons->SetSourceRect(0, 0, static_cast<long>(cell), static_cast<long>(cell));
    HudPainter::DrawTinted(m_icons.get(), iconX, iconY, iconS, iconS, 1.0f, 1.0f, 1.0f, 0.35f);
    if (icon != None)
    {
        m_icons->SetSourceRect(static_cast<long>(cell * static_cast<float>(icon)), 0, static_cast<long>(cell), static_cast<long>(cell));
        HudPainter::DrawTinted(m_icons.get(), iconX, iconY, iconS, iconS, iconColor.r, iconColor.g, iconColor.b, iconColor.a);
    }

    // 名前と、その下の小さな説明（またはゲージ）
    const float s = layout.itemTextScale;
    const float textX = iconX + cell * iconS + 18.0f;
    const bool hasSecondLine = sub.has_value() || showGauge;
    const float titleY = hasSecondLine ? y + plateH * 0.5f - UI2Text::WORD_ROW_HEIGHT * s : y + (plateH - UI2Text::WORD_ROW_HEIGHT * s) * 0.5f;
    text.DrawWord(title, textX, titleY, s, titleColor);

    const float secondY = y + plateH * 0.5f + 2.0f;
    if (sub)
    {
        text.DrawWord(*sub, textX, secondY, s * 0.8f, HudColors::DIM);
    }
    if (showGauge && white)
    {
        // 白い四角（8x8）を伸ばしてゲージにする
        const float gaugeW = 170.0f;
        const float gaugeH = 10.0f;
        const float gy = secondY + 8.0f;
        const float px = 1.0f / white->GetWidth();
        HudPainter::DrawTinted(white, textX, gy, gaugeW * px, gaugeH * px, 1.0f, 1.0f, 1.0f, 0.18f);
        const float rate = std::clamp(m_item.pickupRate, 0.0f, 1.0f);
        HudPainter::DrawTinted(white, textX, gy, gaugeW * rate * px, gaugeH * px, HudColors::FAIR.r, HudColors::FAIR.g, HudColors::FAIR.b, 1.0f);
    }
}
