#include "Game/UI/LapRankHud.h"

#include <algorithm>

void LapRankHud::Init(ID3D11Device* device)
{
    // ラップカウンターUIの初期化（1, 2, 3, / が横に並ぶ）
    m_lap = std::make_unique<Sprite2D>();
    m_lap->Load(device, "Asset/Texture/UI2/ui2_lap_digits.png");

    // 順位UIの初期化（2×2 で 1位〜4位）
    m_rank = std::make_unique<Sprite2D>();
    m_rank->Load(device, "Asset/Texture/UI2/ui2_rank.png");
}

void LapRankHud::SetLap(int currentLap)
{
    // 1〜3の範囲に収めて保存する
    m_currentLap = std::clamp(currentLap, 1, 3);
}

void LapRankHud::SetRank(int rank)
{
    if (!m_rank) return;

    // 順位を1〜4の範囲に収める（安全対策）
    rank = std::clamp(rank, 1, 4);

    // 縦2行 × 横2列 のレイアウト
    constexpr int COLUMNS = 2;
    constexpr int ROWS = 2;
    constexpr float FRAME_WIDTH = 1.0f / COLUMNS;
    constexpr float FRAME_HEIGHT = 1.0f / ROWS;

    // rankが 1ならインデックス0(0,0)、2なら1(1,0)、3なら2(0,1)、4なら3(1,1)
    const int index = rank - 1;
    const int col = index % COLUMNS;
    const int row = index / COLUMNS;

    m_rank->SetUVRect(col * FRAME_WIDTH, row * FRAME_HEIGHT, FRAME_WIDTH, FRAME_HEIGHT);
}

void LapRankHud::SetLapUV(Sprite2D* sprite, int index)
{
    if (!sprite) return;

    constexpr int COLUMNS = 4;
    constexpr int ROWS = 1;
    constexpr float FRAME_WIDTH = 1.0f / COLUMNS;
    constexpr float FRAME_HEIGHT = 1.0f / ROWS;

    const int col = index % COLUMNS;
    const int row = index / COLUMNS;
    sprite->SetUVRect(col * FRAME_WIDTH, row * FRAME_HEIGHT, FRAME_WIDTH, FRAME_HEIGHT);
}

void LapRankHud::Draw(HudPainter& painter, const GameSceneUILayout& layout)
{
    // --- ラップカウンターの描画 ---
    if (m_lap)
    {
        // 数字の下に黒い板を敷き、左に「LAP」
        HudPainter::DrawTinted(painter.Plate(), layout.lapPlatePos.x, layout.lapPlatePos.y,
            layout.lapPlateScale.x, layout.lapPlateScale.y, HudColors::PLATE.r, HudColors::PLATE.g, HudColors::PLATE.b, layout.plateAlpha);
        painter.DrawLabel(HudLabel::Lap, layout.lapLabelPos.x, layout.lapLabelPos.y, layout.labelScale, 1.0f, 1.0f, 1.0f, 0.7f);

        m_lap->SetScale(layout.lapScale, layout.lapScale);
        m_lap->SetColor(1.0f, 1.0f, 1.0f, 1.0f);

        // 現在のラップの描画
        m_lap->SetPos(layout.lapPos.x, layout.lapPos.y);
        SetLapUV(m_lap.get(), m_currentLap - 1);
        m_lap->Draw();

        // スラッシュ 「/」 の描画
        m_lap->SetPos(
            layout.lapPos.x + (layout.lapSlashOffset.x * layout.lapScale),
            layout.lapPos.y + (layout.lapSlashOffset.y * layout.lapScale));
        SetLapUV(m_lap.get(), 3);
        m_lap->Draw();

        // 最大ラップ 「3」 の描画
        m_lap->SetPos(
            layout.lapPos.x + (layout.lapMaxOffset.x * layout.lapScale),
            layout.lapPos.y + (layout.lapMaxOffset.y * layout.lapScale));
        SetLapUV(m_lap.get(), 2);
        m_lap->Draw();
    }

    // 順位の描画（右端に付けた板の上）
    if (m_rank)
    {
        HudPainter::DrawTinted(painter.PlateLeft(), layout.rankPlatePos.x, layout.rankPlatePos.y,
            layout.rankPlateScale.x, layout.rankPlateScale.y, HudColors::PLATE.r, HudColors::PLATE.g, HudColors::PLATE.b, layout.plateAlpha);

        m_rank->SetScale(layout.rankScale, layout.rankScale);
        m_rank->SetColor(1.0f, 1.0f, 1.0f, 1.0f);
        m_rank->SetPos(layout.rankPos.x, layout.rankPos.y);
        m_rank->Draw();
    }
}
