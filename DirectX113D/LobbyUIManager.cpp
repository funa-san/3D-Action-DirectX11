#include "LobbyUIManager.h"
#include "LobbyScene.h"
#include "MultiplayerManager.h"
#include "LocalBotManager.h"
#include "SpriteManager.h"
#include "Sound.h"
#include "TimeManager.h"
#include "MathUtility.h"
#include "JsonRead.h"
#include "RoomListUI.h"

#include <cmath>
#include <string>
#include <imgui.h>
#include <fstream>
#include <iomanip>
#include <nlohmann/json.hpp>

using json = nlohmann::json;

void LobbyUIManager::Init(ID3D11Device* device)
{
    // 2D UIの初期化（UI2：ゲーム画面と同じ黒い斜めの板にそろえた画像。並び（格子）は前の画像と同じ）
    m_soloLogo = std::make_unique<Sprite2D>();
    m_soloLogo->Load(device, "Asset/Texture/UI2/ui2_mode_solo.png");
    m_soloLogo->SetOriginCenter();

    m_multiLogo = std::make_unique<Sprite2D>();
    m_multiLogo->Load(device, "Asset/Texture/UI2/ui2_mode_multi.png");
    m_multiLogo->SetOriginCenter();

    // 帯・準備完了・準備中は、切り出した1段の「左端の縦の真ん中」を原点にする
    // （画像全体の中心を原点にすると、1段だけ切り出した時に原点が段の外になり、位置がずれていた）
    m_lobbyBarBg = std::make_unique<Sprite2D>();
    m_lobbyBarBg->Load(device, "Asset/Texture/UI2/ui2_lobby_bar.png");
    m_lobbyBarBg->SetOrigin(0.0f, m_lobbyBarBg->GetHeight() / 8.0f); // 縦に4段

    m_readyText = std::make_unique<Sprite2D>();
    m_readyText->Load(device, "Asset/Texture/UI2/ui2_lobby_ready.png");
    m_readyText->SetOrigin(0.0f, m_readyText->GetHeight() / 8.0f);   // 縦に4段

    m_waitText = std::make_unique<Sprite2D>();
    m_waitText->Load(device, "Asset/Texture/UI2/ui2_lobby_wait.png");
    m_waitText->SetOrigin(0.0f, m_waitText->GetHeight() / 2.0f);

    m_startPromptUI = std::make_unique<Sprite2D>();
    m_startPromptUI->Load(device, "Asset/Texture/UI2/ui2_lobby_start.png");
    m_startPromptUI->SetOriginCenter();

    m_text.Init(device);

    m_plateSprite = std::make_unique<Sprite2D>();
    m_plateSprite->Load(device, "Asset/Texture/UI2/ui2_plate.png");
    m_segSprite = std::make_unique<Sprite2D>();
    m_segSprite->Load(device, "Asset/Texture/UI2/ui2_edge.png");

    // JSONから座標をロード
    LoadConfig();

    // 初期位置を画面の右外に設定
    m_soloCurrentPos = { 4000.0f, m_soloTargetPos.y };
    m_multiCurrentPos = { 4000.0f, m_multiTargetPos.y };

    // バーの初期位置は画面の左外にしておく
    for (int i = 0; i < 4; ++i) {
        m_playerBarCurrentPos[i] = { -5000.0f, m_playerBarTargetPos[i].y };
    }
}

void LobbyUIManager::Update(LobbyState state, int readyCount, int cursorIndex)
{
    const float UI_HIDE_POS_X = -2000.0f;  // モードロゴが退場する左外
    const float BAR_HIDE_POS_X = -3000.0f; // バーが待機する左外

    // フレームレートに依存しない補間係数に変換する（60FPS時と同じ曲線になる）
    const float dt = TimeManager::Instance().GetDeltaTime();
    const float lerpT = MathUtility::FrameRateIndependentLerp(m_uiLerpSpeed, dt);
    const float scaleLerpT = MathUtility::FrameRateIndependentLerp(0.15f, dt);

    auto& net = MultiplayerManager::Instance();
    const auto& players = net.GetPlayersInRoom(); // 現在部屋にいる人のリスト

    // アニメーション座標の計算
    switch (state)
    {
    case LobbyState::ModeSelect:
    {
        m_soloCurrentPos.x += (m_soloTargetPos.x - m_soloCurrentPos.x) * lerpT;
        m_soloCurrentPos.y += (m_soloTargetPos.y - m_soloCurrentPos.y) * lerpT;
        m_multiCurrentPos.x += (m_multiTargetPos.x - m_multiCurrentPos.x) * lerpT;
        m_multiCurrentPos.y += (m_multiTargetPos.y - m_multiCurrentPos.y) * lerpT;

        // モード選択中はすべてのバーを左外に隠しておく
        for (int i = 0; i < 4; ++i)
        {
            m_playerBarCurrentPos[i].x = BAR_HIDE_POS_X;
        }

        float targetSolo = (cursorIndex == 0) ? 1.2f : 0.8f;
        float targetMulti = (cursorIndex == 1) ? 1.2f : 0.8f;
        m_soloAnimScale += (targetSolo - m_soloAnimScale) * scaleLerpT;
        m_multiAnimScale += (targetMulti - m_multiAnimScale) * scaleLerpT;
        break;
    }

    case LobbyState::RoomSelect:
    {
        // 部屋の一覧を出している間は、ロゴもプレイヤーの帯も画面の外に置く
        m_soloCurrentPos.x += (UI_HIDE_POS_X - m_soloCurrentPos.x) * lerpT;
        m_multiCurrentPos.x += (UI_HIDE_POS_X - m_multiCurrentPos.x) * lerpT;
        for (int i = 0; i < 4; ++i)
        {
            m_playerBarCurrentPos[i].x = BAR_HIDE_POS_X;
        }

        // 次に部屋へ入った時、その部屋の人数ぶん増えたとして音を鳴らす
        m_previousPlayerCount = 0;
        break;
    }

    case LobbyState::TransitionToMulti:
    case LobbyState::WaitingForMatch:
    {
        m_soloCurrentPos.x += (UI_HIDE_POS_X - m_soloCurrentPos.x) * lerpT;
        m_multiCurrentPos.x += (UI_HIDE_POS_X - m_multiCurrentPos.x) * lerpT;

        // 人が増えた瞬間にSEを鳴らす
        if (players.size() > m_previousPlayerCount)
        {
            Sound::Instance().Play(SOUND_LABEL::RankingSE);
        }
        m_previousPlayerCount = players.size(); // 人数を更新しておく

        // 現在の部屋の人数分だけ目標を画面内に設定し、スライドインさせる
        // もし人が抜けたら空いた枠のUIは左外(BAR_HIDE_POS_X)に戻っていく
        for (int i = 0; i < 4; ++i)
        {
            float targetX = BAR_HIDE_POS_X;
            if (i < players.size()) {
                targetX = m_playerBarTargetPos[i].x;
            }

            m_playerBarCurrentPos[i].x += (targetX - m_playerBarCurrentPos[i].x) * lerpT;
            m_playerBarCurrentPos[i].y += (m_playerBarTargetPos[i].y - m_playerBarCurrentPos[i].y) * lerpT;
        }
        break;
    }
    }

    // スプライトに座標とスケールを適用
    if (m_soloLogo)
    {
        m_soloLogo->SetPos(m_soloCurrentPos.x, m_soloCurrentPos.y);
        m_soloLogo->SetScale(m_soloScale.x * m_soloAnimScale, m_soloScale.y * m_soloAnimScale);
        float color = (cursorIndex == 0 || state != LobbyState::ModeSelect) ? 1.0f : 0.5f;
        m_soloLogo->SetColor(color, color, color, 1.0f);
    }

    if (m_multiLogo)
    {
        m_multiLogo->SetPos(m_multiCurrentPos.x, m_multiCurrentPos.y);
        m_multiLogo->SetScale(m_multiScale.x * m_multiAnimScale, m_multiScale.y * m_multiAnimScale);
        float color = (cursorIndex == 1 || state != LobbyState::ModeSelect) ? 1.0f : 0.5f;
        m_multiLogo->SetColor(color, color, color, 1.0f);
    }
}

void LobbyUIManager::Draw(LobbyState state)
{
    SpriteManager::Instance().Begin();

    if (state == LobbyState::ModeSelect || state == LobbyState::TransitionToMulti)
    {
        if (m_soloLogo)  m_soloLogo->Draw();
        if (m_multiLogo) m_multiLogo->Draw();
    }

    if (state == LobbyState::TransitionToMulti || state == LobbyState::WaitingForMatch)
    {
        auto& net = MultiplayerManager::Instance();
        const auto& players = net.GetPlayersInRoom();

        // 4人分のバーを描画
        for (int i = 0; i < 4; ++i)
        {
            // 完全に画面外(-1500以下)にある場合は描画処理をスキップ
            if (m_playerBarCurrentPos[i].x <= -1500.0f) continue;

            // 背景バーの描画
            if (m_lobbyBarBg)
            {
                m_lobbyBarBg->SetPos(m_playerBarCurrentPos[i].x, m_playerBarCurrentPos[i].y);
                m_lobbyBarBg->SetScale(m_playerBarScale.x, m_playerBarScale.y);
                float vTop = i * 0.25f;
                m_lobbyBarBg->SetUVRect(0.0f, vTop, 1.0f, 0.25f);
                m_lobbyBarBg->SetColor(1.0f, 1.0f, 1.0f, 1.0f);
                m_lobbyBarBg->Draw();
            }

            //テキストの描画
            if (i < players.size())
            {
                // 実際のネットワークから準備完了状態を取得
                uint8_t id = players[i];
                bool isReady = net.IsPlayerReady(id);

                if (isReady && m_readyText)
                {
                    float textX = m_playerBarCurrentPos[i].x + m_readyTextOffset[i].x;
                    float textY = m_playerBarCurrentPos[i].y + m_readyTextOffset[i].y;

                    m_readyText->SetPos(textX, textY);
                    m_readyText->SetScale(m_readyTextScale[i], m_readyTextScale[i]);
                    float vTop = i * 0.25f;
                    m_readyText->SetUVRect(0.0f, vTop, 1.0f, 0.25f);
                    m_readyText->SetColor(1.0f, 1.0f, 1.0f, 1.0f);
                    m_readyText->Draw();
                }
                else if (!isReady && m_waitText)
                {
                    float textX = m_playerBarCurrentPos[i].x + m_waitTextOffset[i].x;
                    float textY = m_playerBarCurrentPos[i].y + m_waitTextOffset[i].y;

                    m_waitText->SetPos(textX, textY);
                    m_waitText->SetScale(m_waitTextScale[i], m_waitTextScale[i]);
                    m_waitText->SetUVRect(0.0f, 0.0f, 1.0f, 1.0f);
                    m_waitText->SetColor(1.0f, 1.0f, 1.0f, 1.0f);
                    m_waitText->Draw();
                }

                // 名前（YOU / BOT）と、往復の時間・bot に掛けている回線
                DrawRowText(id, m_playerBarCurrentPos[i].x, m_playerBarCurrentPos[i].y);
            }
        }

        // 部屋の名前と操作の案内（1行目の帯と一緒に滑り込む）
        if (m_playerBarCurrentPos[0].x > -1500.0f)
        {
            const float slideX = m_playerBarCurrentPos[0].x - m_playerBarTargetPos[0].x;
            const uint8_t roomId = net.GetMyRoomId();
            if (roomId != NO_ROOM)
            {
                const UI2Text::Color white{};
                float cursor = m_titlePos.x + slideX;
                cursor += m_text.DrawWord(UI2Text::Word::Room, cursor, m_titlePos.y, m_titleScale, white);
                cursor += 8.0f * m_titleScale;

                // 数字はことばと字の高さをそろえ、縦の真ん中を合わせる
                m_text.DrawNumberInline(std::to_string(roomId + 1), cursor, m_titlePos.y, m_titleScale, white, 0.75f);
            }

            m_text.DrawWord(UI2Text::Word::LobbyHint, m_hintPos.x + slideX, m_hintPos.y, m_hintScale, { 1.0f, 1.0f, 1.0f, 0.85f });
        }
        // ホスト＆全員準備完了時にスタートプロンプトを表示
        bool isHost = net.IsHost();
        bool isEveryoneReady = (players.size() > 0) && (net.GetReadyMemberCount() == players.size());

        if (isHost && isEveryoneReady && m_startPromptUI)
        {
            m_startPromptUI->SetPos(m_startPromptPos.x, m_startPromptPos.y);
            m_startPromptUI->SetScale(m_startPromptScale.x, m_startPromptScale.y);
            m_startPromptUI->SetColor(1.0f, 1.0f, 1.0f, 1.0f);
            m_startPromptUI->Draw();
        }
    }

    SpriteManager::Instance().End();
}

void LobbyUIManager::DrawRowText(uint8_t id, float x, float y)
{
    auto& net = MultiplayerManager::Instance();
    const float s = m_rowTextScale;
    const float wordH = UI2Text::WORD_ROW_HEIGHT * s;
    const UI2Text::Color white{};
    const UI2Text::Color dim = { 1.0f, 1.0f, 1.0f, 0.6f };

    const LocalBot* bot = LocalBotManager::Instance().FindByClientId(id);
    const float nameX = x + m_nameOffsetX;

    if (id == net.GetMyClientId())
    {
        m_text.DrawWord(UI2Text::Word::You, nameX, y - wordH * 0.5f, s, white);

        // 自分の往復の時間（サーバーまで行って帰ってくるまで）。遅いほど黄・赤
        const float ping = net.GetCurrentPing();
        if (ping > 0.0f)
        {
            const UI2Text::Color c = (ping > 200.0f) ? UI2Text::Color{ 0.90f, 0.22f, 0.23f, 1.0f }
                : (ping > 100.0f) ? UI2Text::Color{ 0.95f, 0.76f, 0.19f, 1.0f } : white;
            const float digitY = y - UI2Text::DIGIT_CELL_HEIGHT * s * 0.5f;
            float cursor = x + m_pingOffsetX;
            cursor += m_text.DrawNumber(std::to_string(static_cast<int>(std::lround(ping))), cursor, digitY, s, c);
            m_text.DrawWord(UI2Text::Word::Ms, cursor, y - wordH * 0.5f + 4.0f * s, s * 0.8f, dim);
        }
        return;
    }

    if (!bot) return; // ほかの PC の人は、P の札だけで分かる

    // 「BOT 1」と、その下に掛けている回線（遅延・揺れ・ロス。0 のものは出さない）
    const LocalBotSettings& settings = bot->GetSettings();
    const bool hasLink = (settings.delayMs > 0 || settings.jitterMs > 0 || settings.lossPercent > 0.0f);
    const float nameY = hasLink ? y - wordH + 2.0f : y - wordH * 0.5f;

    // 数字は DrawNumberInline で「BOT」と字の高さをそろえる（そのまま並べると、数字だけ大きく上に飛び出す）
    float cursor = nameX;
    cursor += m_text.DrawWord(UI2Text::Word::Bot, cursor, nameY, s, white);
    m_text.DrawNumberInline(std::to_string(bot->GetNumber()), cursor, nameY, s, white);

    if (!hasLink) return;

    // 小さすぎると読めないので、名前の 0.85 倍まで
    const float ss = s * 0.85f;
    const float subY = y - 1.0f;
    const UI2Text::Color label = { 1.0f, 1.0f, 1.0f, 0.8f };
    cursor = nameX;

    // 「遅延 100ms」「揺れ 20ms」「ロス 10%」を並べる
    auto drawItem = [&](UI2Text::Word word, int value, UI2Text::Word unit)
        {
            cursor += m_text.DrawWord(word, cursor, subY, ss, label);
            cursor += m_text.DrawNumberInline(std::to_string(value), cursor, subY, ss, white, 0.62f);
            cursor += m_text.DrawWord(unit, cursor, subY, ss, label);
            cursor += 10.0f * ss;
        };
    if (settings.delayMs > 0) drawItem(UI2Text::Word::Delay, settings.delayMs, UI2Text::Word::Ms);
    if (settings.jitterMs > 0) drawItem(UI2Text::Word::Jitter, settings.jitterMs, UI2Text::Word::Ms);
    if (settings.lossPercent > 0.0f) drawItem(UI2Text::Word::Loss, static_cast<int>(std::lround(settings.lossPercent)), UI2Text::Word::Percent);
}

void LobbyUIManager::DrawRoomList(const std::optional<std::array<RoomSummary, ROOM_COUNT>>& rooms, int cursor, bool isEntering)
{
    if (!m_plateSprite || !m_segSprite) return;

    SpriteManager::Instance().Begin();

    const UI2Text::Color white{};
    const UI2Text::Color ink = { 0.04f, 0.05f, 0.06f, 1.0f };
    const UI2Text::Color dim = { 1.0f, 1.0f, 1.0f, 0.6f };
    constexpr float PLATE_W = 500.0f; ///< 1行の板の幅
    constexpr float PLATE_H = 50.0f;  ///< 1行の板の高さ
    constexpr float TEXT_S = 0.5f;    ///< 行の文字の大きさ

    const float x = m_roomListPos.x;
    float y = m_roomListPos.y;

    // 見出し
    m_text.DrawWord(UI2Text::Word::RoomSelectTitle, x, y, 0.62f, white);
    y += 56.0f;

    if (!rooms)
    {
        // 一覧は入室の直後に届く。届くまでは選ばせない
        m_text.DrawWord(UI2Text::Word::RoomLoading, x, y, TEXT_S, dim);
        SpriteManager::Instance().End();
        return;
    }

    // 行の文字は板の縦の真ん中にそろえる
    const float wordY = (PLATE_H - UI2Text::WORD_ROW_HEIGHT * TEXT_S) * 0.5f;

    for (int row = 0; row < RoomListUI::ROW_COUNT; ++row)
    {
        const bool isSelected = (row == cursor);
        const bool canEnter = (row == RoomListUI::AUTO_ROW) || RoomListUI::CanEnter((*rooms)[row - 1]);
        const float rowX = x + (isSelected ? 18.0f : 0.0f);
        const float rowY = y + row * m_roomRowSpacing;
        const float alpha = canEnter ? 1.0f : 0.4f;

        // 選んでいる行だけ白い板（左に赤い目印）、ほかは黒い板
        const float sx = PLATE_W / m_plateSprite->GetWidth();
        const float sy = PLATE_H / m_plateSprite->GetHeight();
        if (isSelected)
        {
            m_plateSprite->SetPos(rowX, rowY); m_plateSprite->SetScale(sx, sy);
            m_plateSprite->SetColor(0.96f, 0.96f, 0.97f, alpha); m_plateSprite->Draw();
            // 左に赤い線（板の左の斜めの辺に沿わせる。線の画像は板と同じ傾きなので、板と同じ倍率で描く）
            m_segSprite->SetPos(rowX - 18.0f * sx, rowY); m_segSprite->SetScale(sx, sy);
            m_segSprite->SetColor(0.85f, 0.15f, 0.17f, 1.0f); m_segSprite->Draw();
        }
        else
        {
            m_plateSprite->SetPos(rowX, rowY); m_plateSprite->SetScale(sx, sy);
            m_plateSprite->SetColor(0.04f, 0.05f, 0.06f, 0.6f * alpha); m_plateSprite->Draw();
        }

        UI2Text::Color main = isSelected ? ink : white;
        UI2Text::Color sub = isSelected ? UI2Text::Color{ 0.04f, 0.05f, 0.06f, 0.7f } : dim;
        main.a *= alpha;
        sub.a *= alpha;

        float cursorX = rowX + 26.0f;
        if (row == RoomListUI::AUTO_ROW)
        {
            m_text.DrawWord(UI2Text::Word::RoomAuto, cursorX, rowY + wordY, TEXT_S, main);
            continue;
        }

        // 「部屋 1　2/4人　ロビーで待っています」
        const RoomSummary& room = (*rooms)[row - 1];
        cursorX += m_text.DrawWord(UI2Text::Word::Room, cursorX, rowY + wordY, TEXT_S, main);
        m_text.DrawNumberInline(std::to_string(row), cursorX, rowY + wordY, TEXT_S, main);
        cursorX = rowX + 150.0f;
        cursorX += m_text.DrawNumberInline(std::to_string(room.memberCount), cursorX, rowY + wordY, TEXT_S, main);
        cursorX += m_text.DrawWord(UI2Text::Word::Slash, cursorX, rowY + wordY, TEXT_S, sub);
        cursorX += m_text.DrawNumberInline(std::to_string(MultiplayerManager::ROOM_CAPACITY), cursorX, rowY + wordY, TEXT_S, main);
        m_text.DrawWord(UI2Text::Word::People, cursorX, rowY + wordY, TEXT_S * 0.8f, sub);

        UI2Text::Word state = UI2Text::Word::RoomWaiting;
        if (room.isRacing) state = UI2Text::Word::RoomRacing;
        else if (room.memberCount >= MultiplayerManager::ROOM_CAPACITY) state = UI2Text::Word::RoomFull;
        else if (room.memberCount == 0) state = UI2Text::Word::RoomEmpty;
        m_text.DrawWord(state, rowX + 270.0f, rowY + wordY + 3.0f, TEXT_S * 0.8f, sub);
    }

    // 操作の案内（入る返事を待っている間は、そのことを出す）
    const float hintY = y + RoomListUI::ROW_COUNT * m_roomRowSpacing + 8.0f;
    m_text.DrawWord(isEntering ? UI2Text::Word::RoomEntering : UI2Text::Word::RoomSelectHint, x, hintY, 0.42f, { 1.0f, 1.0f, 1.0f, 0.85f });

    SpriteManager::Instance().End();
}

void LobbyUIManager::DrawImGui(bool isModeSelected, bool isHost, bool isMeReady, int currentPlayers, int readyPlayers, int maxPlayers)
{
#ifdef _DEBUG
    // 右側に固定したパネルに、ロビーの状態とUIの配置をまとめて出す（ゲーム画面には重ねない）
    m_editorPanels.BeginInspector("ロビー");

    // ----------------------------------------
    // ロビーの状態（元は画面の中央に出していた案内）
    // ----------------------------------------
    if (ImGui::CollapsingHeader("ロビーの状態", ImGuiTreeNodeFlags_DefaultOpen))
    {
        if (!isModeSelected)
        {
            ImGui::TextUnformatted("--- モード選択 ---");
            ImGui::Spacing(); ImGui::Spacing();
            ImGui::TextUnformatted("[Up/Down] モードを選ぶ");
            ImGui::TextUnformatted("[Enter] 決定");
        }
        else
        {
            ImGui::TextUnformatted("--- 部屋の状態 ---");

            // 部屋に入るまでは、画面中央の一覧で選んでいる
            const uint8_t roomId = MultiplayerManager::Instance().GetMyRoomId();
            if (roomId == NO_ROOM)
            {
                ImGui::TextUnformatted("部屋を選んでいます（画面中央の一覧）");
                ImGui::TextUnformatted("[Esc] / [B] でモード選択に戻る");
            }
            else
            {
                ImGui::Text("部屋 %d に入っています（[Esc] / [B] で出る）", roomId + 1);
            }
            ImGui::Text("部屋の人数: %d / %d", currentPlayers, maxPlayers);
            ImGui::Text("準備完了　: %d / %d", readyPlayers, currentPlayers);
            ImGui::Spacing();

            // 準備完了の割合
            float progress = static_cast<float>(readyPlayers) / static_cast<float>(currentPlayers > 0 ? currentPlayers : 1);
            ImGui::ProgressBar(progress, ImVec2(-1, 0), "準備の進み具合");
            ImGui::Spacing();

            // 自分の現在の状態を色付きで表示
            if (isMeReady)
            {
                ImGui::TextColored(ImVec4(0.0f, 1.0f, 0.0f, 1.0f), ">>> 準備完了 <<<");
            }
            else
            {
                ImGui::TextColored(ImVec4(1.0f, 0.5f, 0.0f, 1.0f), ">>> 準備中… <<<");
            }
            ImGui::Spacing();

            // 権限に応じた操作案内
            if (isHost)
            {
                if (isMeReady && readyPlayers == currentPlayers)
                {
                    ImGui::TextColored(ImVec4(0.0f, 1.0f, 1.0f, 1.0f), "[ホスト] 全員そろいました！\n[Space] か [LT]+[RT] でスタート");
                }
                else
                {
                    ImGui::TextUnformatted("[ホスト] [Enter] で準備完了／取り消し");
                }
            }
            else
            {
                ImGui::TextUnformatted("[参加者] [Enter] で準備完了／取り消し");
            }
        }
    }

    // ----------------------------------------
    // bot（PC1台で、自分を入れて最大4人で走る）
    // ----------------------------------------
    if (ImGui::CollapsingHeader("bot（PC1台で対戦）", ImGuiTreeNodeFlags_DefaultOpen))
    {
        LocalBotManager::Instance().DrawDebugGUI();
    }

    // ----------------------------------------
    // UIの配置（開発者用）
    // ----------------------------------------
    ImGui::SeparatorText("UIの配置");

    // 名前が切れないよう、スライダーは幅の55%にして残りを名前に使う
    // 同じ名前は ## の後ろで区別する（画面には ## より前だけが出る）
    ImGui::PushItemWidth(ImGui::GetContentRegionAvail().x * 0.55f);

    if (ImGui::CollapsingHeader("スタートの案内（ホスト）", ImGuiTreeNodeFlags_DefaultOpen))
    {
        ImGui::DragFloat2("位置##Prompt", &m_startPromptPos.x, 1.0f);
        ImGui::DragFloat2("拡大率##Prompt", &m_startPromptScale.x, 0.01f);
    }

    if (ImGui::CollapsingHeader("ソロのボタン", ImGuiTreeNodeFlags_DefaultOpen))
    {
        ImGui::DragFloat2("止まる位置##Solo", &m_soloTargetPos.x, 1.0f);
        ImGui::DragFloat2("拡大率##Solo", &m_soloScale.x, 0.01f);
    }
    if (ImGui::CollapsingHeader("マルチのボタン", ImGuiTreeNodeFlags_DefaultOpen))
    {
        ImGui::DragFloat2("止まる位置##Multi", &m_multiTargetPos.x, 1.0f);
        ImGui::DragFloat2("拡大率##Multi", &m_multiScale.x, 0.01f);
    }
    if (ImGui::CollapsingHeader("プレイヤーの帯", ImGuiTreeNodeFlags_DefaultOpen))
    {
        ImGui::DragFloat2("拡大率（全員）##Bar", &m_playerBarScale.x, 0.01f);
        ImGui::Spacing(); ImGui::Separator();

        for (int i = 0; i < 4; ++i)
        {
            // PushID で区切っているので、この中は4人とも同じ名前でよい
            ImGui::PushID(i);
            const std::string prefix = "プレイヤー " + std::to_string(i + 1);

            ImGui::TextColored(ImVec4(1, 1, 0, 1), "%s", prefix.c_str());
            ImGui::DragFloat2("帯の止まる位置", &m_playerBarTargetPos[i].x, 1.0f);

            ImGui::Spacing();
            ImGui::DragFloat2("「待機中」の位置のずれ", &m_waitTextOffset[i].x, 1.0f);
            ImGui::DragFloat("「待機中」の拡大率", &m_waitTextScale[i], 0.01f);

            ImGui::Spacing();
            ImGui::DragFloat2("「準備完了」の位置のずれ", &m_readyTextOffset[i].x, 1.0f);
            ImGui::DragFloat("「準備完了」の拡大率", &m_readyTextScale[i], 0.01f);

            ImGui::Separator();
            ImGui::PopID();
        }
    }

    if (ImGui::CollapsingHeader("部屋の名前・名前・往復の時間", ImGuiTreeNodeFlags_DefaultOpen))
    {
        ImGui::DragFloat2("「部屋 1」の位置##Text", &m_titlePos.x, 1.0f);
        ImGui::DragFloat("「部屋 1」の大きさ##Text", &m_titleScale, 0.01f);
        ImGui::DragFloat2("操作の案内の位置##Text", &m_hintPos.x, 1.0f);
        ImGui::DragFloat("操作の案内の大きさ##Text", &m_hintScale, 0.01f);
        ImGui::DragFloat("名前の位置（帯の左端から）##Text", &m_nameOffsetX, 1.0f);
        ImGui::DragFloat("往復の時間の位置（帯の左端から）##Text", &m_pingOffsetX, 1.0f);
        ImGui::DragFloat("帯の中の文字の大きさ##Text", &m_rowTextScale, 0.01f);
    }

    ImGui::DragFloat("アニメーションの速さ", &m_uiLerpSpeed, 0.01f, 0.01f, 1.0f);

    ImGui::PopItemWidth();
    ImGui::Separator();

    if (ImGui::Button("ロビーの配置をJSONに保存", ImVec2(-1, 30))) { SaveConfig(); }
    if (ImGui::Button("登場アニメーションを再生", ImVec2(-1, 30)))
    {
        m_soloCurrentPos = { 4000.0f, m_soloTargetPos.y };
        m_multiCurrentPos = { 4000.0f, m_multiTargetPos.y };
        for (int i = 0; i < 4; ++i) m_playerBarCurrentPos[i] = { -2000.0f, m_playerBarTargetPos[i].y };
    }

    m_editorPanels.EndInspector();
    m_editorPanels.DrawConsole();
#endif
}

bool LobbyUIManager::IsTransitionComplete() const
{
    // ロゴが画面外（-800.0f）まで退場したかを判定
    return m_soloCurrentPos.x < -800.0f;
}

void LobbyUIManager::SetupRematchAnimation()
{
    // モード選択のロゴはすでに選んだ後なので、左外に隠しておく
    m_soloCurrentPos.x = -1000.0f;
    m_multiCurrentPos.x = -1000.0f;

    // バーをアニメーションの開始位置（左外）にセットする
    for (int i = 0; i < 4; ++i)
    {
        m_playerBarCurrentPos[i].x = -2000.0f;
        // y座標は初期化時のまま（m_playerBarTargetPos[i].y）にしておく
    }
}


void LobbyUIManager::SaveConfig()
{
    json j;
    j["startPrompt"]["pos"] = { m_startPromptPos.x, m_startPromptPos.y };
    j["startPrompt"]["scale"] = { m_startPromptScale.x, m_startPromptScale.y };

    j["solo"]["targetPos"] = { m_soloTargetPos.x, m_soloTargetPos.y };
    j["solo"]["scale"] = { m_soloScale.x, m_soloScale.y };
    j["multi"]["targetPos"] = { m_multiTargetPos.x, m_multiTargetPos.y };
    j["multi"]["scale"] = { m_multiScale.x, m_multiScale.y };

    for (int i = 0; i < 4; ++i) {
        j["bars"]["pos"][i] = { m_playerBarTargetPos[i].x, m_playerBarTargetPos[i].y };
        j["bars"]["waitTextOffset"][i] = { m_waitTextOffset[i].x, m_waitTextOffset[i].y };
        j["bars"]["waitTextScale"][i] = m_waitTextScale[i];
        j["bars"]["readyTextOffset"][i] = { m_readyTextOffset[i].x, m_readyTextOffset[i].y };
        j["bars"]["readyTextScale"][i] = m_readyTextScale[i];
    }
    j["bars"]["scale"] = { m_playerBarScale.x, m_playerBarScale.y };

    j["text"]["titlePos"] = { m_titlePos.x, m_titlePos.y };
    j["text"]["titleScale"] = m_titleScale;
    j["text"]["hintPos"] = { m_hintPos.x, m_hintPos.y };
    j["text"]["hintScale"] = m_hintScale;
    j["text"]["nameOffsetX"] = m_nameOffsetX;
    j["text"]["pingOffsetX"] = m_pingOffsetX;
    j["text"]["rowTextScale"] = m_rowTextScale;

    std::ofstream file(m_lobbyConfigPath);
    if (file.is_open()) file << std::setw(4) << j << std::endl;
}

void LobbyUIManager::LoadConfig()
{
    // ファイルが無い・壊れている時は、既定値のまま起動する
    json j;
    if (!JsonRead::LoadFile(m_lobbyConfigPath, j)) return;

    // 形の違う項目は読み飛ばす（手で書き換えたファイルでも落ちない）
    const json& startPrompt = JsonRead::Child(j, "startPrompt");
    JsonRead::Float2(JsonRead::Child(startPrompt, "pos"), m_startPromptPos);
    JsonRead::Float2(JsonRead::Child(startPrompt, "scale"), m_startPromptScale);

    const json& solo = JsonRead::Child(j, "solo");
    JsonRead::Float2(JsonRead::Child(solo, "targetPos"), m_soloTargetPos);
    JsonRead::Float2(JsonRead::Child(solo, "scale"), m_soloScale);

    const json& multi = JsonRead::Child(j, "multi");
    JsonRead::Float2(JsonRead::Child(multi, "targetPos"), m_multiTargetPos);
    JsonRead::Float2(JsonRead::Child(multi, "scale"), m_multiScale);

    const json& bars = JsonRead::Child(j, "bars");
    for (size_t i = 0; i < m_playerBarTargetPos.size(); ++i)
    {
        if (JsonRead::Float2(JsonRead::Element(JsonRead::Child(bars, "pos"), i), m_playerBarTargetPos[i]))
        {
            // 画面の左の外に置かれた値は使わず、中央に戻す
            if (m_playerBarTargetPos[i].x < 0.0f) m_playerBarTargetPos[i].x = 640.0f;
        }

        JsonRead::Float2(JsonRead::Element(JsonRead::Child(bars, "waitTextOffset"), i), m_waitTextOffset[i]);
        JsonRead::Float(JsonRead::Element(JsonRead::Child(bars, "waitTextScale"), i), m_waitTextScale[i]);
        JsonRead::Float2(JsonRead::Element(JsonRead::Child(bars, "readyTextOffset"), i), m_readyTextOffset[i]);
        JsonRead::Float(JsonRead::Element(JsonRead::Child(bars, "readyTextScale"), i), m_readyTextScale[i]);
    }
    JsonRead::Float2(JsonRead::Child(bars, "scale"), m_playerBarScale);

    const json& text = JsonRead::Child(j, "text");
    JsonRead::Float2(JsonRead::Child(text, "titlePos"), m_titlePos);
    JsonRead::Float(JsonRead::Child(text, "titleScale"), m_titleScale);
    JsonRead::Float2(JsonRead::Child(text, "hintPos"), m_hintPos);
    JsonRead::Float(JsonRead::Child(text, "hintScale"), m_hintScale);
    JsonRead::Float(JsonRead::Child(text, "nameOffsetX"), m_nameOffsetX);
    JsonRead::Float(JsonRead::Child(text, "pingOffsetX"), m_pingOffsetX);
    JsonRead::Float(JsonRead::Child(text, "rowTextScale"), m_rowTextScale);
}