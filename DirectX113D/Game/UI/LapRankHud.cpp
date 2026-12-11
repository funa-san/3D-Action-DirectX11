#include "Game/UI/LapRankHud.h"

#include <algorithm>

namespace
{
    // 板と線の画像の形（画像を描き直したら測り直す）
    constexpr float PLATE_LEFT_HEIGHT = 256.0f; ///< 右端に付ける板の画像の高さ
    constexpr float PLATE_LEFT_SKEW = 48.0f;    ///< その板の左の辺が、上から下までに左へずれる幅
    constexpr float EDGE_HEIGHT = 96.0f;        ///< 斜めの線の画像の高さ
    constexpr float EDGE_SKEW = 24.0f;          ///< 線の画像が、上から下までに左へずれる幅
    constexpr float EDGE_RIGHT_AT_TOP = 36.0f;  ///< 線の画像の上の行で、線の右の端

    constexpr HudRgb LAP_ACCENT = { 0.45f, 0.48f, 0.54f }; ///< 周回の板の線（順位の線より目立たない灰色）
    constexpr int FINAL_LAP = 3;
    constexpr HudRgb FINAL_LAP_COLOR = { 1.0f, 0.30f, 0.26f }; ///< 最後の周の数字の色
}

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
    m_rankIndex = rank - 1;

    // 縦2行 × 横2列 のレイアウト（1ST, 2ND / 3RD, 4TH）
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

void LapRankHud::DrawRightPlate(HudPainter& painter, const DirectX::XMFLOAT2& pos, const DirectX::XMFLOAT2& scale,
    float plateAlpha, const HudRgb& accent)
{
    HudPainter::DrawTinted(painter.PlateLeft(), pos.x, pos.y, scale.x, scale.y,
        HudColors::PLATE.r, HudColors::PLATE.g, HudColors::PLATE.b, plateAlpha);

    // 線の画像は板と傾きが違うので、高さと傾きが板の左の辺に合うように縦と横を別々に伸ばす
    const float plateH = PLATE_LEFT_HEIGHT * scale.y;
    const float edgeSY = plateH / EDGE_HEIGHT;
    const float edgeSX = (PLATE_LEFT_SKEW * scale.x) / EDGE_SKEW;

    // 線の右の端を、板の左の辺にぴったり付ける（板の左上は pos.x + PLATE_LEFT_SKEW * scale.x）
    const float plateTopLeftX = pos.x + PLATE_LEFT_SKEW * scale.x;
    const float edgeX = plateTopLeftX - EDGE_RIGHT_AT_TOP * edgeSX;
    HudPainter::DrawTinted(painter.Edge(), edgeX, pos.y, edgeSX, edgeSY, accent.r, accent.g, accent.b, 1.0f);
}

void LapRankHud::Draw(HudPainter& painter, const GameSceneUILayout& layout)
{
    // --- 順位（右上にいちばん大きく。線は順位の色） ---
    if (m_rank)
    {
        DrawRightPlate(painter, layout.rankPlatePos, layout.rankPlateScale, layout.plateAlpha, HudColors::RANK[m_rankIndex]);

        m_rank->SetScale(layout.rankScale, layout.rankScale);
        m_rank->SetColor(1.0f, 1.0f, 1.0f, 1.0f);
        m_rank->SetPos(layout.rankPos.x, layout.rankPos.y);
        m_rank->Draw();
    }

    // --- 周回（順位の下。左に「LAP」、右に「1 / 3」） ---
    if (m_lap)
    {
        DrawRightPlate(painter, layout.lapPlatePos, layout.lapPlateScale, layout.plateAlpha, LAP_ACCENT);
        painter.DrawLabel(HudLabel::Lap, layout.lapLabelPos.x, layout.lapLabelPos.y, layout.labelScale, 1.0f, 1.0f, 1.0f, 0.7f);

        const float s = layout.lapScale;
        m_lap->SetScale(s, s);

        // 今の周（最後の周だけ赤くする）
        const HudRgb current = (m_currentLap >= FINAL_LAP) ? FINAL_LAP_COLOR : HudRgb{ 1.0f, 1.0f, 1.0f };
        m_lap->SetColor(current.r, current.g, current.b, 1.0f);
        m_lap->SetPos(layout.lapPos.x, layout.lapPos.y);
        SetLapUV(m_lap.get(), m_currentLap - 1);
        m_lap->Draw();

        // 「/」と全部の周の数「3」は少し暗くして、今の周を目立たせる
        m_lap->SetColor(0.72f, 0.75f, 0.80f, 1.0f);
        m_lap->SetPos(layout.lapPos.x + layout.lapSlashOffset.x * s, layout.lapPos.y + layout.lapSlashOffset.y * s);
        SetLapUV(m_lap.get(), 3);
        m_lap->Draw();

        m_lap->SetPos(layout.lapPos.x + layout.lapMaxOffset.x * s, layout.lapPos.y + layout.lapMaxOffset.y * s);
        SetLapUV(m_lap.get(), FINAL_LAP - 1);
        m_lap->Draw();
    }
}
