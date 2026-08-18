#include "LobbyUIManager.h"
#include "LobbyScene.h"     // LobbyStateの定義用
#include "SpriteManager.h"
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

    m_lobbyBar = std::make_unique<Sprite2D>();
    m_lobbyBar->Load(device, "Asset/Texture/Lobbyber.png");
    m_lobbyBar->SetOriginCenter();
    m_lobbyBar->SetUV(0.0f, 0.0f, 1.0f, 0.25f);

    // JSONから座標をロード
    LoadConfig();

    // 初期位置を画面の右外に設定
    m_soloCurrentPos = { 4000.0f, m_soloTargetPos.y };
    m_multiCurrentPos = { 4000.0f, m_multiTargetPos.y };
    m_lobbyBarCurrentPos = { 4000.0f, m_lobbyBarTargetPos.y };
}

void LobbyUIManager::Update(LobbyState state, int readyCount, int cursorIndex)
{
    const float UI_HIDE_POS_X = -1000.0f; // 画面左外
    const float UI_START_POS_X = 4000.0f; // 画面右外

    // アニメーション座標の計算
    switch (state)
    {
    case LobbyState::ModeSelect:
    {
        m_soloCurrentPos.x += (m_soloTargetPos.x - m_soloCurrentPos.x) * m_uiLerpSpeed;
        m_soloCurrentPos.y += (m_soloTargetPos.y - m_soloCurrentPos.y) * m_uiLerpSpeed;
        m_multiCurrentPos.x += (m_multiTargetPos.x - m_multiCurrentPos.x) * m_uiLerpSpeed;
        m_multiCurrentPos.y += (m_multiTargetPos.y - m_multiCurrentPos.y) * m_uiLerpSpeed;

        m_lobbyBarCurrentPos.x = UI_START_POS_X;

        float targetSolo = (cursorIndex == 0) ? 1.2f : 0.8f;
        float targetMulti = (cursorIndex == 1) ? 1.2f : 0.8f;
        m_soloAnimScale += (targetSolo - m_soloAnimScale) * 0.15f;
        m_multiAnimScale += (targetMulti - m_multiAnimScale) * 0.15f;
        break;
    }

    case LobbyState::TransitionToMulti:
    case LobbyState::WaitingForMatch:
        m_soloCurrentPos.x += (UI_HIDE_POS_X - m_soloCurrentPos.x) * m_uiLerpSpeed;
        m_multiCurrentPos.x += (UI_HIDE_POS_X - m_multiCurrentPos.x) * m_uiLerpSpeed;

        m_lobbyBarCurrentPos.x += (m_lobbyBarTargetPos.x - m_lobbyBarCurrentPos.x) * m_uiLerpSpeed;
        m_lobbyBarCurrentPos.y += (m_lobbyBarTargetPos.y - m_lobbyBarCurrentPos.y) * m_uiLerpSpeed;
        break;
    }

    // スプライトに座標とスケールを適用
    if (m_soloLogo)
    {
        m_soloLogo->SetPos(m_soloCurrentPos.x, m_soloCurrentPos.y);
        // JSONで読み込んだベーススケールに アニメーション倍率を掛ける
        m_soloLogo->SetScale(m_soloScale.x * m_soloAnimScale, m_soloScale.y * m_soloAnimScale);

        // 選ばれていない時は暗く(0.5f)、選ばれている時は本来の明るさ(1.0f)にする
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

    if (m_lobbyBar)
    {
        m_lobbyBar->SetPos(m_lobbyBarCurrentPos.x, m_lobbyBarCurrentPos.y);
        m_lobbyBar->SetScale(m_lobbyBarScale.x, m_lobbyBarScale.y);
    }

    // 人数に応じてプログレスバーのUVを切り替える
    if (m_lobbyBar)
    {
        int current = readyCount;
        if (current <= 0) current = 1;
        if (current > 4)  current = 4;

        const float FRAME_WIDTH = 0.5f;
        const float FRAME_HEIGHT = 0.5f;

        int index = current - 1;
        int col = index % 2;
        int row = index / 2;

        float uLeft = col * FRAME_WIDTH;
        float vTop = row * FRAME_HEIGHT;
        float uRight = uLeft + FRAME_WIDTH;
        float vBottom = vTop + FRAME_HEIGHT;

        m_lobbyBar->SetUV(uLeft, vTop, uRight, vBottom);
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
        if (m_lobbyBar) m_lobbyBar->Draw();
    }

    SpriteManager::Instance().End();
}

void LobbyUIManager::DrawImGui(bool isModeSelected, bool isHost, bool isMeReady, int currentPlayers, int readyPlayers, int maxPlayers)
{
#ifdef _DEBUG
    // ----------------------------------------
    // ゲーム内案内用のImGui（プレイヤー向け）
    // ----------------------------------------
    ImGui::SetNextWindowPos(ImVec2(1280.0f / 2.0f - 150.0f, 720.0f / 2.0f - 100.0f), ImGuiCond_Once);
    ImGui::SetNextWindowSize(ImVec2(300.0f, 220.0f), ImGuiCond_Once);

    ImGui::Begin("Lobby Menu", nullptr, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize);

    if (!isModeSelected)
    {
        ImGui::Text("--- Select Game Mode ---");
        ImGui::Spacing(); ImGui::Spacing();
        ImGui::Text("[Up/Down] Select Mode");
        ImGui::Text("[Enter] Confirm");
    }
    else
    {
        ImGui::Text("--- Room Status ---");
        ImGui::Text("Players in Room: %d / %d", currentPlayers, maxPlayers);
        ImGui::Text("Ready Players  : %d / %d", readyPlayers, currentPlayers);
        ImGui::Spacing();

        // 進行度バー
        float progress = static_cast<float>(readyPlayers) / static_cast<float>(currentPlayers > 0 ? currentPlayers : 1);
        ImGui::ProgressBar(progress, ImVec2(-1, 0), "Ready Progress");
        ImGui::Spacing();

        // 【UI演出】自分の現在の状態を色付きで表示
        if (isMeReady) {
            ImGui::TextColored(ImVec4(0.0f, 1.0f, 0.0f, 1.0f), ">>> YOU ARE READY <<<");
        }
        else {
            ImGui::TextColored(ImVec4(1.0f, 0.5f, 0.0f, 1.0f), ">>> WAITING... <<<");
        }
        ImGui::Spacing();

        // 【UI演出】権限に応じた操作案内
        if (isHost)
        {
            if (isMeReady && readyPlayers == currentPlayers) {
                ImGui::TextColored(ImVec4(0.0f, 1.0f, 1.0f, 1.0f), "[Host] ALL READY!\nPress [Enter] to START GAME!");
            }
            else {
                ImGui::Text("[Host] Press [Enter] to Ready/Cancel");
            }
        }
        else
        {
            ImGui::Text("[Client] Press [Enter] to Ready/Cancel");
        }
    }
    ImGui::End();
    // ----------------------------------------
    // 開発者設定用のImGui
    // ----------------------------------------
    ImGui::Begin("Lobby UI Setup");

    if (ImGui::CollapsingHeader("Solo Mode UI", ImGuiTreeNodeFlags_DefaultOpen))
    {
        ImGui::DragFloat2("Solo Target Pos", &m_soloTargetPos.x, 1.0f);
        ImGui::DragFloat2("Solo Scale", &m_soloScale.x, 0.01f);
    }
    if (ImGui::CollapsingHeader("Multi Mode UI", ImGuiTreeNodeFlags_DefaultOpen))
    {
        ImGui::DragFloat2("Multi Target Pos", &m_multiTargetPos.x, 1.0f);
        ImGui::DragFloat2("Multi Scale", &m_multiScale.x, 0.01f);
    }
    if (ImGui::CollapsingHeader("Lobby Bar UI", ImGuiTreeNodeFlags_DefaultOpen))
    {
        ImGui::DragFloat2("Bar Target Pos", &m_lobbyBarTargetPos.x, 1.0f);
        ImGui::DragFloat2("Bar Scale", &m_lobbyBarScale.x, 0.01f);
    }

    ImGui::DragFloat("Animation Speed", &m_uiLerpSpeed, 0.01f, 0.01f, 1.0f);
    ImGui::Separator();

    if (ImGui::Button("Save Config to JSON", ImVec2(200, 30)))
    {
        SaveConfig();
    }
    if (ImGui::Button("Replay Animation", ImVec2(200, 30)))
    {
        m_soloCurrentPos = { 4000.0f, m_soloTargetPos.y };
        m_multiCurrentPos = { 4000.0f, m_multiTargetPos.y };
    }
    ImGui::End();
#endif
}

bool LobbyUIManager::IsTransitionComplete() const
{
    // ロゴが画面外（-800.0f）まで退場したかを判定
    return m_soloCurrentPos.x < -800.0f;
}

void LobbyUIManager::SaveConfig()
{
    json j;
    j["solo"]["targetPos"] = { m_soloTargetPos.x, m_soloTargetPos.y };
    j["solo"]["scale"] = { m_soloScale.x, m_soloScale.y };
    j["multi"]["targetPos"] = { m_multiTargetPos.x, m_multiTargetPos.y };
    j["multi"]["scale"] = { m_multiScale.x, m_multiScale.y };
    j["lobbyBar"]["targetPos"] = { m_lobbyBarTargetPos.x, m_lobbyBarTargetPos.y };
    j["lobbyBar"]["scale"] = { m_lobbyBarScale.x, m_lobbyBarScale.y };

    std::ofstream file(m_lobbyConfigPath);
    if (file.is_open())
    {
        file << std::setw(4) << j << std::endl;
    }
}

void LobbyUIManager::LoadConfig()
{
    std::ifstream file(m_lobbyConfigPath);
    if (!file.is_open()) return;

    json j;
    try { file >> j; }
    catch (...) { return; }

    if (j.contains("solo")) {
        m_soloTargetPos = { j["solo"]["targetPos"][0], j["solo"]["targetPos"][1] };
        m_soloScale = { j["solo"]["scale"][0], j["solo"]["scale"][1] };
    }
    if (j.contains("multi")) {
        m_multiTargetPos = { j["multi"]["targetPos"][0], j["multi"]["targetPos"][1] };
        m_multiScale = { j["multi"]["scale"][0], j["multi"]["scale"][1] };
    }
    if (j.contains("lobbyBar")) {
        m_lobbyBarTargetPos = { j["lobbyBar"]["targetPos"][0], j["lobbyBar"]["targetPos"][1] };
        m_lobbyBarScale = { j["lobbyBar"]["scale"][0], j["lobbyBar"]["scale"][1] };
    }
}