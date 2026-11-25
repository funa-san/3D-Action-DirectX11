#include "Game/UI/HudPainter.h"

#include <algorithm>

void HudPainter::Init(ID3D11Device* device)
{
    // 板・帯・目盛り・小さな文字（白い画像は描く時に色を掛ける）
    m_plate = std::make_unique<Sprite2D>();
    m_plate->Load(device, "Asset/Texture/UI2/ui2_plate.png");
    m_plateLeft = std::make_unique<Sprite2D>();
    m_plateLeft->Load(device, "Asset/Texture/UI2/ui2_plate_left.png");
    m_white = std::make_unique<Sprite2D>();
    m_white->Load(device, "Asset/Texture/UI2/ui2_white.png");
    m_edge = std::make_unique<Sprite2D>();
    m_edge->Load(device, "Asset/Texture/UI2/ui2_edge.png");
    m_labels = std::make_unique<Sprite2D>();
    m_labels->Load(device, "Asset/Texture/UI2/ui2_labels.png");

    // 速度の数字（1〜9, 0 が横に並ぶ）。スピードメーターと順位表の数字で使う
    m_speedDigits = std::make_unique<Sprite2D>();
    m_speedDigits->Load(device, "Asset/Texture/UI2/ui2_speed_digits.png");

    // P の札（縦に 1P〜4P）。順位表・お知らせ・リザルトで使う
    m_playerChips = std::make_unique<Sprite2D>();
    m_playerChips->Load(device, "Asset/Texture/UI2/ui2_player.png");

    m_text.Init(device);
}

void HudPainter::DrawTinted(Sprite2D* sprite, float x, float y, float sx, float sy, float r, float g, float b, float a)
{
    if (!sprite) return;
    sprite->SetPos(x, y);
    sprite->SetScale(sx, sy);
    sprite->SetColor(r, g, b, a);
    sprite->Draw();
}

void HudPainter::DrawLabel(HudLabel label, float x, float y, float scale, float r, float g, float b, float a)
{
    if (!m_labels) return;
    m_labels->SetVerticalFrame(static_cast<int>(label), 3);
    DrawTinted(m_labels.get(), x, y, scale, scale, r, g, b, a);
}

void HudPainter::SetSpeedDigit(Sprite2D* sprite, int number)
{
    if (!sprite) return;

    // 1列に並んだ画像用のUV切り取り
    const int uvIndex = (number == 0) ? 9 : (number - 1);
    sprite->SetUVRect(uvIndex * 0.1f, 0.0f, 0.1f, 1.0f);
}

void HudPainter::SetPlayerChip(Sprite2D* sprite, int playerIndex)
{
    if (!sprite) return;

    // 縦に4分割 (1枠の高さは 0.25f)
    playerIndex = std::clamp(playerIndex, 0, 3);
    sprite->SetUVRect(0.0f, playerIndex * 0.25f, 1.0f, 0.25f);
}
