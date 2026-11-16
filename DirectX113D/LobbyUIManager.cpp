#include "LobbyUIManager.h"
#include "LobbyScene.h"
#include "MultiplayerManager.h"
#include "LocalBotManager.h"
#include "SpriteManager.h"
#include "Sound.h"
#include "TimeManager.h"
#include "MathUtility.h"
#include "JsonRead.h"

#include <cmath>
#include <imgui.h>
#include <fstream>
#include <iomanip>
#include <nlohmann/json.hpp>

using json = nlohmann::json;

void LobbyUIManager::Init(ID3D11Device* device)
{
    // 2D UIの初期化
    m_soloLogo = std::make_unique<Sprite2D>();
    m_soloLogo->Load(device, "Asset/Texture/SolomodeUI.png");
    m_soloLogo->SetOriginCenter();

    m_multiLogo = std::make_unique<Sprite2D>();
    m_multiLogo->Load(device, "Asset/Texture/MultimodeUI.png");
    m_multiLogo->SetOriginCenter();

    m_lobbyBarBg = std::make_unique<Sprite2D>();
    m_lobbyBarBg->Load(device, "Asset/Texture/LobbyberUI.png");
    m_lobbyBarBg->SetOriginCenter();

    m_readyText = std::make_unique<Sprite2D>();
    m_readyText->Load(device, "Asset/Texture/JunbikanryouUI.png");
    m_readyText->SetOriginCenter();

    m_waitText = std::make_unique<Sprite2D>();
    m_waitText->Load(device, "Asset/Texture/junbityuUI.png");
    m_waitText->SetOriginCenter();

    m_startPromptUI = std::make_unique<Sprite2D>();
    m_startPromptUI->Load(device, "Asset/Texture/LTRT.png");
    m_startPromptUI->SetOriginCenter();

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
            }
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
}