#include "DebugUIManager.h"
#include "CarController.h"
#include "CameraComponent.h"
#include "MultiplayerManager.h"
#include "GameConfig.h"
#include "SceneManager.h"
#include "StageEditorScene.h"
#include "LightingManager.h"
#include "PostProcess.h"
#include "GameSceneUI.h"

#include <imgui.h>

void DebugUIManager::Init(
    ID3D11Device* device,
    std::shared_ptr<CarController> carController,
    std::shared_ptr<CameraComponent> cameraComp,
    TransformData* allOffset,
    std::map<std::string, TransformData>* objectTransforms,
    const std::string& savePath,
    MultiplayerManager* multiplayerManager,
    GameSceneUI* gameUI)
{
    m_pDevice = device;
    m_carController = carController;
    m_cameraComp = cameraComp;
    m_pAllOffset = allOffset;
    m_pObjectTransforms = objectTransforms;
    m_savePath = savePath;
    m_multiplayerManager = multiplayerManager;
    m_gameUI = gameUI;
}

static void DrawInspectorVec3(const char* label, float* values, float resetValue = 0.0f, float speed = 0.1f)
{
    ImGui::PushID(label);
    ImGui::Columns(2, nullptr, false);
    ImGui::SetColumnWidth(0, 110.0f);
    ImGui::TextUnformatted(label);
    ImGui::NextColumn();

    ImGui::PushItemWidth(-1);
    ImGui::DragFloat3("##v", values, speed);
    ImGui::PopItemWidth();

    ImGui::Columns(1);
    ImGui::PopID();
}

static void DrawInspectorFloat(const char* label, float* value, float min = 0.0f, float max = 0.0f, float speed = 0.1f)
{
    ImGui::PushID(label);
    ImGui::Columns(2, nullptr, false);
    ImGui::SetColumnWidth(0, 110.0f);
    ImGui::TextUnformatted(label);
    ImGui::NextColumn();

    ImGui::PushItemWidth(-1);
    if (min < max) {
        ImGui::SliderFloat("##f", value, min, max, "%.2f");
    }
    else {
        ImGui::DragFloat("##f", value, speed, 0.0f, 0.0f, "%.2f");
    }
    ImGui::PopItemWidth();

    ImGui::Columns(1);
    ImGui::PopID();
}

bool DebugUIManager::Draw()
{
    // レース情報
    if (m_carController)
    {
        ImGui::SetNextWindowPos(ImVec2(16, 16), ImGuiCond_Always);
        ImGui::SetNextWindowBgAlpha(0.4f);
        ImGui::Begin("HUD_Overlay", nullptr,
            ImGuiWindowFlags_NoDecoration |
            ImGuiWindowFlags_AlwaysAutoResize |
            ImGuiWindowFlags_NoFocusOnAppearing |
            ImGuiWindowFlags_NoNav);

        //　一番上にFPSを表示
        ImGui::TextColored(ImVec4(1.0f, 1.0f, 1.0f, 1.0f), "FPS: %.0f", ImGui::GetIO().Framerate);

        // フレームレート非依存の検証用コントロール
        // ここを動かしても車の速度・他車の同期・ドリフトの挙動が
        // 一切変わらないことを実演できるようにしている
        {
            TimeManager& time = TimeManager::Instance();

            bool unlimited = (time.GetTargetFps() <= 0.0f);
            if (ImGui::Checkbox("Unlimited", &unlimited))
            {
                time.SetTargetFps(unlimited ? 0.0f : TimeManager::DEFAULT_TARGET_FPS);
            }

            if (!unlimited)
            {
                float targetFps = time.GetTargetFps();

                ImGui::PushItemWidth(120.0f);
                if (ImGui::SliderFloat("Target", &targetFps,
                    TimeManager::MIN_TARGET_FPS, TimeManager::MAX_TARGET_FPS, "%.0f fps"))
                {
                    time.SetTargetFps(targetFps);
                }
                ImGui::PopItemWidth();

                // 検証でよく使う値へのショートカット
                if (ImGui::SmallButton("30"))  time.SetTargetFps(30.0f);
                ImGui::SameLine();
                if (ImGui::SmallButton("60"))  time.SetTargetFps(60.0f);
                ImGui::SameLine();
                if (ImGui::SmallButton("120")) time.SetTargetFps(120.0f);
            }
        }

        ImGui::Separator();

        ImGui::TextColored(ImVec4(0.2f, 0.8f, 1.0f, 1.0f), "RACE MONITOR");
        ImGui::Separator();
        ImGui::Text("LAP : %d / 3", m_carController->GetRaceData().GetCurrentLap());
        ImGui::Text("TIME: %.2f s", m_carController->GetRaceData().GetCurrentLapTime());

        float bestTime = m_carController->GetRaceData().GetBestLapTime();
        if (bestTime < 9000.0f) {
            ImGui::TextColored(ImVec4(1.0f, 0.84f, 0.0f, 1.0f), "BEST: %.2f s", bestTime);
        }
        else {
            ImGui::TextDisabled("BEST: --.--");
        }
        ImGui::End();
    }

    // 右側固定
    ImGuiIO& io = ImGui::GetIO();
    float panelWidth = 380.0f;
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x - panelWidth, 0), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(panelWidth, io.DisplaySize.y), ImGuiCond_Always);

    ImGuiWindowFlags inspectorFlags =
        ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoResize |
        ImGuiWindowFlags_NoCollapse;

    ImGui::Begin("Inspector", nullptr, inspectorFlags);

    // 下部のボタン領域を確保し、残りをタブに割り当てる
    // （高さを負で指定すると「下から◯ピクセル空ける」意味になる）
    const float footerHeight = ImGui::GetFrameHeightWithSpacing() * 2.0f + 24.0f;

    ImGui::BeginChild("InspectorBody", ImVec2(0.0f, -footerHeight));

    if (ImGui::BeginTabBar("InspectorTabs"))
    {
        if (ImGui::BeginTabItem("Network"))
        {
            DrawNetworkTab();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Player"))
        {
            DrawPlayerTab();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Graphics"))
        {
            DrawGraphicsTab();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Game UI"))
        {
            DrawGameUITab();
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }

    ImGui::EndChild();

    // --- 下部固定: タブを切り替えても常に押せるアクション ---
    ImGui::Separator();

    if (ImGui::Button("Save Transform Config", ImVec2(-1, 30)))
    {
        if (m_cameraComp && m_pAllOffset && m_pObjectTransforms)
        {
            GameConfig::SaveTransformConfig(m_savePath, m_cameraComp, *m_pAllOffset, *m_pObjectTransforms);
        }
        if (m_carController) m_carController->SaveConfig();
    }

    bool changeToStageEditor = false;
    if (ImGui::Button("Open Stage Editor", ImVec2(-1, 26)))
    {
        changeToStageEditor = true;
    }

    ImGui::End();

    if (changeToStageEditor && m_pDevice)
    {
        SceneManager::Instance().ChangeScene(std::make_unique<StageEditorScene>(), m_pDevice);
        return true;
    }

    return false;
}

void DebugUIManager::DrawNetworkTab()
{
    if (!m_multiplayerManager)
    {
        ImGui::TextDisabled("MultiplayerManager is not attached.");
        return;
    }

    if (ImGui::CollapsingHeader("Multiplayer & Network", ImGuiTreeNodeFlags_DefaultOpen))
    {
        if (m_multiplayerManager)
        {
            bool isOnline = m_multiplayerManager->IsOnlineMode();
            ImGui::Text("Status: %s", isOnline ? "ONLINE (Connected)" : "OFFLINE (Solo)");
            ImGui::Text("My Client ID: %d", (int)m_multiplayerManager->GetMyClientId());
            ImGui::Text("Room Members: %d / %d",
                m_multiplayerManager->GetRoomMemberCount(),
                m_multiplayerManager->GetTargetPlayerCount());

            ImGui::Spacing();

            // パケットロス率シミュレーション
            m_multiplayerManager->DrawDebugGUI();

            ImGui::Spacing();
            float currentPing = m_multiplayerManager->GetCurrentPing();

            // Ping値に応じて色を変える（50ms以下なら緑、それ以上なら黄〜赤）
            ImVec4 pingColor = (currentPing < 50.0f) ? ImVec4(0.2f, 1.0f, 0.2f, 1.0f) : ImVec4(1.0f, 0.6f, 0.0f, 1.0f);
            ImGui::TextColored(pingColor, "Latency (Ping): %.1f ms", currentPing);

            ImGui::PushItemWidth(-1);
            // 波形グラフ（縦軸は0〜100msで固定。超えるとグラフの上に突き抜けます）
            ImGui::PlotLines("##PingGraph",
                m_multiplayerManager->GetPingHistory(), MultiplayerManager::HISTORY_SIZE,
                m_multiplayerManager->GetPingHistoryOffset(),
                nullptr, 0.0f, 100.0f, ImVec2(0, 50));
            ImGui::PopItemWidth();

            ImGui::Spacing();
            ImGui::SeparatorText("Remote Cars");

            // 接続中の他車一覧
            const auto& networkCars = m_multiplayerManager->GetNetworkCars();
            if (ImGui::TreeNode("Remote Vehicles", "Connected Cars (%zu)", networkCars.size()))
            {
                for (const auto& [id, carPtr] : networkCars)
                {
                    if (ImGui::TreeNode((void*)(intptr_t)id, "Client [%d]", id))
                    {
                        ImGui::Text("Pos: (%.1f, %.1f)", carPtr->GetPosX(), carPtr->GetPosZ());
                        ImGui::Text("Vel: (%.2f, %.2f)", carPtr->GetVelX(), carPtr->GetVelZ());
                        ImGui::Text("Packet Age: %u ms", carPtr->GetLastPacketAgeMs());
                        ImGui::Text("Progress: %.2f", carPtr->GetRaceProgress());
                        ImGui::Text("Is Finished: %s", carPtr->IsFinished() ? "YES" : "NO");
                        ImGui::TreePop();
                    }
                }
                ImGui::TreePop();
            }
        }
        else
        {
            ImGui::TextDisabled("MultiplayerManager is not attached.");
        }
    }
}

void DebugUIManager::DrawPlayerTab()
{
    if (m_pAllOffset && ImGui::CollapsingHeader("Transform (Car Root)", ImGuiTreeNodeFlags_DefaultOpen))
    {
        DrawInspectorVec3("Position", &m_pAllOffset->posX, 0.0f, 0.5f);
        DrawInspectorVec3("Rotation", &m_pAllOffset->rotX, 0.0f, 1.0f);
        DrawInspectorFloat("Scale", &m_pAllOffset->scale, 0.01f, 10.0f, 0.01f);
    }

    if (m_cameraComp && ImGui::CollapsingHeader("Camera", ImGuiTreeNodeFlags_DefaultOpen))
    {
        if (m_cameraComp && ImGui::CollapsingHeader("Camera Component"))
        {
            DrawInspectorVec3("Eye", &m_cameraComp->GetEye().x, 0.0f, 1.0f);
            DrawInspectorVec3("Target", &m_cameraComp->GetTarget().x, 0.0f, 1.0f);
            DrawInspectorFloat("Distance", &m_cameraComp->GetDistance(), 50.0f, 1000.0f, 5.0f);
            DrawInspectorFloat("Height", &m_cameraComp->GetHeight(), 10.0f, 500.0f, 5.0f);

            if (ImGui::Button("Reset to Default", ImVec2(-1, 24)))
            {
                m_cameraComp->GetEye() = { 0.0f, 200.0f, -600.0f };
                m_cameraComp->GetTarget() = { 0.0f, 0.0f, 0.0f };
            }
        }
    }

    if (m_carController && ImGui::CollapsingHeader("Vehicle Physics", ImGuiTreeNodeFlags_DefaultOpen))
    {
        m_carController->DrawDebugGUI();
    }
}

void DebugUIManager::DrawGraphicsTab()
{
    if (ImGui::CollapsingHeader("Lighting", ImGuiTreeNodeFlags_DefaultOpen))
    {
        LightingManager::Instance().DrawDebugGUI();
    }

    if (ImGui::CollapsingHeader("Post Process", ImGuiTreeNodeFlags_DefaultOpen))
    {
        if (auto* pp = PostProcessAccess::Get())
        {
            pp->DrawDebugGUI();
        }
    }
}

void DebugUIManager::DrawGameUITab()
{
    if (!m_gameUI)
    {
        ImGui::TextDisabled("GameSceneUI is not attached.");
        return;
    }

    m_gameUIEditor.Draw(*m_gameUI);
}