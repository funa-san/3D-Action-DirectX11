#include "Game/UI/ResultHud.h"
#include "Engine/Audio/ISoundPlayer.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

void ResultHud::Init(ID3D11Device* device, ISoundPlayer& sound)
{
    // 順位のバーがスライドしてくる時の音を鳴らす窓口
    m_sound = &sound;

    // 縦に 1位〜4位の帯
    m_rankingBar = std::make_unique<Sprite2D>();
    m_rankingBar->Load(device, "Asset/Texture/UI2/ui2_result_bar.png");

    // タイムの数字（7×2。「.」と「+」を足した）
    m_timeDigits = std::make_unique<Sprite2D>();
    m_timeDigits->Load(device, "Asset/Texture/UI2/ui2_time_digits.png");

    m_select = std::make_unique<Sprite2D>();
    m_select->Load(device, "Asset/Texture/UI2/ui2_select.png"); // 文字だけ（縦に3つ）。板は描く時に敷く
}

void ResultHud::UpdateTimer(float dt, bool isRanking)
{
    // ImGuiのテスト再生中の場合はそちらを優先
    if (m_isPreview)
    {
        m_animTimer += dt;
        return;
    }

    // ランキング画面に入った瞬間に、タイマーとSEの記録を戻す
    if (isRanking && !m_wasRanking)
    {
        m_animTimer = 0.0f;
        m_sePlayed.fill(false);
    }

    // ランキング画面中はずっとタイマーを進める
    if (isRanking)
    {
        m_animTimer += dt;
    }

    m_wasRanking = isRanking;
}

void ResultHud::TogglePreview()
{
    m_isPreview = !m_isPreview;
    if (m_isPreview)
    {
        m_animTimer = 0.0f;
        m_sePlayed.fill(false); // プレビューのたびにSEも最初から鳴らす
    }
}

void ResultHud::DrawPreview(HudPainter& painter, const GameSceneUILayout& layout)
{
    if (!m_isPreview) return;

    // ダミーのランキングデータとタイムを作成
    const std::array<int, MAX_RACE_PLAYERS> dummyRank = { 0, 1, 2, 3 }; // 1P, 2P, 3P, 4P
    const std::array<float, MAX_RACE_PLAYERS> dummyTime = { 65.21f, 72.45f, 85.99f, -1.0f };
    DrawRanking(painter, layout, dummyRank, dummyTime);
}

void ResultHud::SetRankingBarUV(Sprite2D* sprite, int rankIndex)
{
    if (!sprite) return;
    // 縦に4分割 (1枠の高さは 0.25f)
    rankIndex = std::clamp(rankIndex, 0, 3);
    sprite->SetUVRect(0.0f, rankIndex * 0.25f, 1.0f, 0.25f);
}

void ResultHud::SetTimeUV(Sprite2D* sprite, char character)
{
    if (!sprite) return;

    // 横7列、縦2行 (1枠の幅1/7、高さ1/2)。上の段 1〜6, +、下の段 7, 8, 9, 0, :, -, .
    const float w = 1.0f / 7.0f;
    const float h = 1.0f / 2.0f;

    int col = 0;
    int row = 0;

    if (character >= '1' && character <= '6')
    {
        col = character - '1';
        row = 0;
    }
    else if (character == '+')
    {
        col = 6;
        row = 0;
    }
    else if (character == '.')
    {
        col = 6;
        row = 1;
    }
    else if (character >= '7' && character <= '9')
    {
        col = character - '7';
        row = 1;
    }
    else if (character == '0')
    {
        col = 3;
        row = 1;
    }
    else if (character == ':')
    {
        col = 4;
        row = 1;
    }
    else if (character == '-')
    {
        col = 5;
        row = 1;
    }

    sprite->SetUVRect(col * w, row * h, w, h);
}

void ResultHud::DrawRanking(HudPainter& painter, const GameSceneUILayout& layout,
    const std::array<int, MAX_RACE_PLAYERS>& finalRanking, const std::array<float, MAX_RACE_PLAYERS>& finalTimes)
{
    Sprite2D* chips = painter.PlayerChips();
    if (!m_rankingBar || !chips || !m_timeDigits) return;

    // 後ろのレース画面を暗くして、表を読む画面にする（内部解像度 1280x720 いっぱい）
    if (Sprite2D* white = painter.White())
    {
        HudPainter::DrawTinted(white, 0.0f, 0.0f, 1280.0f / 8.0f, 720.0f / 8.0f, 0.0f, 0.0f, 0.0f, layout.resultDimAlpha);
    }

    for (int i = 0; i < 4; ++i)
    {
        const int playerIndex = finalRanking[i];

        // 誰もゴールしていない/存在しない順位の場合はスキップ
        if (playerIndex < 0) continue;

        // 1位は遅延0秒、2位は0.3秒というように遅らせる
        const float delay = i * 0.3f;
        const float duration = 0.6f; // 各バーの移動にかかる時間

        // スライドし始めた瞬間にSEを鳴らす
        if (m_animTimer >= delay && !m_sePlayed[i])
        {
            if (m_sound) m_sound->Play(SOUND_LABEL::RankingSE);
            m_sePlayed[i] = true;
        }

        // アニメーションの進行割合を算出
        float t = std::clamp((m_animTimer - delay) / duration, 0.0f, 1.0f);

        // イージング
        const float invT = 1.0f - t;
        t = 1.0f - (invT * invT * invT);

        // 画面右外 から layout.resultRankPos へ移動
        const float startX = 3000.0f;
        const float targetX = layout.resultRankPos[i].x;

        const float baseX = startX + (targetX - startX) * t;
        const float baseY = layout.resultRankPos[i].y;

        // バーの描画
        m_rankingBar->SetPos(baseX, baseY);
        m_rankingBar->SetScale(layout.resultBarScale, layout.resultBarScale);
        m_rankingBar->SetColor(1.0f, 1.0f, 1.0f, 1.0f);
        SetRankingBarUV(m_rankingBar.get(), i);
        m_rankingBar->Draw();

        // 〇Pの描画
        const float playerX = baseX + layout.resultPlayerOffset[i].x;
        const float playerY = baseY + layout.resultPlayerOffset[i].y;
        chips->SetPos(playerX, playerY);
        chips->SetScale(layout.resultPlayerScale[i], layout.resultPlayerScale[i]);
        chips->SetColor(1.0f, 1.0f, 1.0f, 1.0f);
        HudPainter::SetPlayerChip(chips, playerIndex);
        chips->Draw();

        // タイムの描画
        const float time = finalTimes[i];
        char timeStr[16];

        if (time > 0.0f)
        {
            const int minutes = static_cast<int>(time) / 60;
            const float seconds = std::fmod(time, 60.0f);
            const int centiseconds = static_cast<int>(std::fmod(time, 1.0f) * 100.0f); // 1/100秒

            // 分:秒.1/100秒（例 1:03.64）
            std::snprintf(timeStr, sizeof(timeStr), "%d:%02d.%02d", minutes, static_cast<int>(seconds), centiseconds);
        }
        else
        {
            // タイムが決まらなかった場合はハイフンにする
            std::snprintf(timeStr, sizeof(timeStr), "-:--.--");
        }

        // 名前（自分は YOU、bot は BOT 1 など。ほかの PC の人は P の札だけ）
        const PlayerName& name = m_names[std::clamp(playerIndex, 0, MAX_RACE_PLAYERS - 1)];
        if (playerIndex == m_localSlot || name.isBot)
        {
            constexpr float NAME_S = 0.55f;
            const float nx = baseX + layout.resultYouOffset.x;
            const float ny = baseY + layout.resultYouOffset.y;
            const UI2Text::Color white{};
            UI2Text& text = painter.Text();
            if (playerIndex == m_localSlot)
            {
                text.DrawWord(UI2Text::Word::You, nx, ny, NAME_S, white);
            }
            else
            {
                const float w = text.DrawWord(UI2Text::Word::Bot, nx, ny, NAME_S, white);
                text.DrawNumberInline(std::to_string(name.botNumber), nx + w, ny, NAME_S, white);
            }
        }

        // タイム描画のスタート座標 (ベース座標 ＋ オフセット)
        const float timeStartX = baseX + layout.resultTimeOffset[i].x;
        const float timeStartY = baseY + layout.resultTimeOffset[i].y;

        // 完走/未完走描画ループを回す
        for (int c = 0; timeStr[c] != '\0'; ++c)
        {
            // X座標を1文字ずつズラしながら描画
            m_timeDigits->SetPos(timeStartX + (c * layout.resultTimeSpacing[i]), timeStartY);
            m_timeDigits->SetScale(layout.resultTimeScale[i], layout.resultTimeScale[i]);
            m_timeDigits->SetColor(1.0f, 1.0f, 1.0f, 1.0f);
            SetTimeUV(m_timeDigits.get(), timeStr[c]);
            m_timeDigits->Draw();
        }
    }
}

void ResultHud::DrawSelect(HudPainter& painter, const GameSceneUILayout& layout, int cursorIndex)
{
    Sprite2D* plate = painter.Plate();
    if (!m_select || !plate) return;

    // 画像は縦に3分割（タイトル・モードセレクト・もう一度）。文字だけの画像なので、下に板を敷く
    const float rowW = m_select->GetWidth();
    const float rowH = m_select->GetHeight() / 3.0f;
    const float s = layout.selectScale;

    // 1段の中心を原点にする（画像全体の中心だと、1段だけ切り出した時に原点が段の外に出てずれる）
    m_select->SetOrigin(rowW * 0.5f, rowH * 0.5f);

    for (int i = 0; i < 3; ++i)
    {
        const bool isSelected = (i == cursorIndex);

        // 選んでいる行だけ少し右へ出し、白い板に黒い文字。ほかは黒い板に白い文字
        const float cx = layout.selectBasePos.x + (isSelected ? 18.0f : 0.0f);
        const float cy = layout.selectBasePos.y + (i - 1) * layout.selectSpacing;
        const float plateSX = rowW * s / plate->GetWidth();
        const float plateSY = rowH * 0.8f * s / plate->GetHeight();
        const float left = cx - rowW * s * 0.5f;
        const float top = cy - rowH * 0.4f * s;

        if (isSelected)
        {
            HudPainter::DrawTinted(plate, left, top, plateSX, plateSY, 0.96f, 0.96f, 0.97f, 1.0f);

            // 左に赤い線（板の左の斜めの辺に沿わせる。線の画像は板と同じ傾きなので、板と同じ倍率で描く）
            HudPainter::DrawTinted(painter.Edge(), left - 18.0f * plateSX, top, plateSX, plateSY,
                HudColors::SPEED_HOT.r, HudColors::SPEED_HOT.g, HudColors::SPEED_HOT.b, 1.0f);
        }
        else
        {
            HudPainter::DrawTinted(plate, left, top, plateSX, plateSY,
                HudColors::PLATE.r, HudColors::PLATE.g, HudColors::PLATE.b, layout.plateAlpha);
        }

        m_select->SetUVRect(0.0f, i / 3.0f, 1.0f, 1.0f / 3.0f);
        const HudRgb ink = isSelected ? HudColors::INK : HudRgb{ 1.0f, 1.0f, 1.0f };
        HudPainter::DrawTinted(m_select.get(), cx, cy, s, s, ink.r, ink.g, ink.b, isSelected ? 1.0f : 0.7f);
    }
}
