#include "Tools/LobbyDevPanel.h"
#include "Game/UI/LobbyUIManager.h"
#include "Game/Bot/LocalBotManager.h"
#include "Network/Session/ILobbyNetwork.h"
#include "NetworkPacket.h"

#include <imgui.h>
#include <string>

void LobbyDevPanel::Draw()
{
    // 右側に固定したパネルに、ロビーの状態とUIの配置をまとめて出す（ゲーム画面には重ねない）
    m_editorPanels.BeginInspector("ロビー");

    if (ImGui::CollapsingHeader("ロビーの状態", ImGuiTreeNodeFlags_DefaultOpen))
    {
        DrawLobbyState();
    }

    // bot（PC1台で、自分を入れて最大4人で走る）
    if (m_targets.localBots && ImGui::CollapsingHeader("bot（PC1台で対戦）", ImGuiTreeNodeFlags_DefaultOpen))
    {
        m_targets.localBots->DrawDebugGUI();
    }

    DrawLayout();

    m_editorPanels.EndInspector();
    m_editorPanels.DrawConsole();
}

void LobbyDevPanel::DrawLobbyState()
{
    const ILobbyNetwork* net = m_targets.network;
    if (!net) return;

    const bool isModeSelected = m_targets.isModeSelected && *m_targets.isModeSelected;
    if (!isModeSelected)
    {
        ImGui::TextUnformatted("--- モード選択 ---");
        ImGui::Spacing(); ImGui::Spacing();
        ImGui::TextUnformatted("[Up/Down] モードを選ぶ");
        ImGui::TextUnformatted("[Enter] 決定");
        return;
    }

    const bool isHost = net->IsHost();
    const bool isMeReady = net->IsPlayerReady(net->GetMyClientId());
    const int currentPlayers = net->GetRoomMemberCount();
    const int readyPlayers = net->GetReadyMemberCount();
    const int maxPlayers = net->GetTargetPlayerCount();

    ImGui::TextUnformatted("--- 部屋の状態 ---");

    // 部屋に入るまでは、画面中央の一覧で選んでいる
    const uint8_t roomId = net->GetMyRoomId();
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

void LobbyDevPanel::DrawLayout()
{
    if (!m_targets.ui) return;
    LobbyUILayout& layout = m_targets.ui->EditLayout();

    ImGui::SeparatorText("UIの配置");

    // 名前が切れないよう、スライダーは幅の55%にして残りを名前に使う
    // 同じ名前は ## の後ろで区別する（画面には ## より前だけが出る）
    ImGui::PushItemWidth(ImGui::GetContentRegionAvail().x * 0.55f);

    if (ImGui::CollapsingHeader("スタートの案内（ホスト）", ImGuiTreeNodeFlags_DefaultOpen))
    {
        ImGui::DragFloat2("位置##Prompt", &layout.startPromptPos.x, 1.0f);
        ImGui::DragFloat2("拡大率##Prompt", &layout.startPromptScale.x, 0.01f);
    }

    if (ImGui::CollapsingHeader("ソロのボタン", ImGuiTreeNodeFlags_DefaultOpen))
    {
        ImGui::DragFloat2("止まる位置##Solo", &layout.soloTargetPos.x, 1.0f);
        ImGui::DragFloat2("拡大率##Solo", &layout.soloScale.x, 0.01f);
    }
    if (ImGui::CollapsingHeader("マルチのボタン", ImGuiTreeNodeFlags_DefaultOpen))
    {
        ImGui::DragFloat2("止まる位置##Multi", &layout.multiTargetPos.x, 1.0f);
        ImGui::DragFloat2("拡大率##Multi", &layout.multiScale.x, 0.01f);
    }
    if (ImGui::CollapsingHeader("プレイヤーの帯", ImGuiTreeNodeFlags_DefaultOpen))
    {
        ImGui::DragFloat2("拡大率（全員）##Bar", &layout.playerBarScale.x, 0.01f);
        ImGui::Spacing(); ImGui::Separator();

        for (int i = 0; i < 4; ++i)
        {
            // PushID で区切っているので、この中は4人とも同じ名前でよい
            ImGui::PushID(i);
            const std::string prefix = "プレイヤー " + std::to_string(i + 1);

            ImGui::TextColored(ImVec4(1, 1, 0, 1), "%s", prefix.c_str());
            ImGui::DragFloat2("帯の止まる位置", &layout.playerBarTargetPos[i].x, 1.0f);

            ImGui::Spacing();
            ImGui::DragFloat2("「待機中」の位置のずれ", &layout.waitTextOffset[i].x, 1.0f);
            ImGui::DragFloat("「待機中」の拡大率", &layout.waitTextScale[i], 0.01f);

            ImGui::Spacing();
            ImGui::DragFloat2("「準備完了」の位置のずれ", &layout.readyTextOffset[i].x, 1.0f);
            ImGui::DragFloat("「準備完了」の拡大率", &layout.readyTextScale[i], 0.01f);

            ImGui::Separator();
            ImGui::PopID();
        }
    }

    if (ImGui::CollapsingHeader("部屋の名前・名前・往復の時間", ImGuiTreeNodeFlags_DefaultOpen))
    {
        ImGui::DragFloat2("操作の案内の位置##Text", &layout.hintPos.x, 1.0f);
        ImGui::DragFloat("操作の案内の大きさ##Text", &layout.hintScale, 0.01f);
        ImGui::DragFloat("名前の位置（帯の左端から）##Text", &layout.nameOffsetX, 1.0f);
        ImGui::DragFloat("往復の時間の位置（帯の左端から）##Text", &layout.pingOffsetX, 1.0f);
        ImGui::DragFloat("帯の中の文字の大きさ##Text", &layout.rowTextScale, 0.01f);
    }

    ImGui::DragFloat("アニメーションの速さ", &layout.uiLerpSpeed, 0.01f, 0.01f, 1.0f);

    ImGui::PopItemWidth();
    ImGui::Separator();

    if (ImGui::Button("ロビーの配置をJSONに保存", ImVec2(-1, 30))) { m_targets.ui->SaveConfig(); }
    if (ImGui::Button("登場アニメーションを再生", ImVec2(-1, 30))) { m_targets.ui->ReplayEntranceAnimation(); }
}
