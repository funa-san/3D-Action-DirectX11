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

        // 一番上にFPSを表示
        ImGui::TextColored(ImVec4(1.0f, 1.0f, 1.0f, 1.0f), "FPS: %.0f", ImGui::GetIO().Framerate);

        // フレームレート非依存の検証用コントロール
        // ここを動かしても車の速度・他車の同期・ドリフトの挙動が
        // 一切変わらないことを実演できるようにしている
        {
            TimeManager& time = TimeManager::Instance();

            bool unlimited = (time.GetTargetFps() <= 0.0f);
            if (ImGui::Checkbox("上限なし", &unlimited))
            {
                time.SetTargetFps(unlimited ? 0.0f : TimeManager::DEFAULT_TARGET_FPS);
            }

            if (!unlimited)
            {
                float targetFps = time.GetTargetFps();

                ImGui::PushItemWidth(120.0f);
                if (ImGui::SliderFloat("目標FPS", &targetFps,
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

        ImGui::TextColored(ImVec4(0.2f, 0.8f, 1.0f, 1.0f), "レース情報");
        ImGui::Separator();
        ImGui::Text("周回: %d / %d", m_carController->GetRaceData().GetCurrentLap(), RACE_LAP_COUNT);
        ImGui::Text("ラップ: %.2f 秒", m_carController->GetRaceData().GetCurrentLapTime());

        float bestTime = m_carController->GetRaceData().GetBestLapTime();
        if (bestTime < 9000.0f) {
            ImGui::TextColored(ImVec4(1.0f, 0.84f, 0.0f, 1.0f), "ベストラップ: %.2f 秒", bestTime);
        }
        else {
            ImGui::TextDisabled("ベストラップ: --.--");
        }
        ImGui::End();
    }

    // 右側に固定し、左端をドラッグして幅だけ変えられるようにする
    // （幅は imgui.ini に保存されるので、次に起動したときも同じ幅になる）
    ImGuiIO& io = ImGui::GetIO();
    constexpr float MIN_PANEL_WIDTH = 380.0f;
    constexpr float DEFAULT_PANEL_WIDTH = 520.0f;
    const float widestPanel = io.DisplaySize.x * 0.6f;
    const float maxPanelWidth = (widestPanel > MIN_PANEL_WIDTH) ? widestPanel : MIN_PANEL_WIDTH;

    // 右上を基準点にして置くと、幅が変わっても右端が画面の右端にそろう
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x, 0.0f), ImGuiCond_Always, ImVec2(1.0f, 0.0f));
    ImGui::SetNextWindowSize(ImVec2(DEFAULT_PANEL_WIDTH, io.DisplaySize.y), ImGuiCond_FirstUseEver);

    // 高さは画面いっぱいに固定し、幅だけを範囲内で変えられるようにする
    ImGui::SetNextWindowSizeConstraints(
        ImVec2(MIN_PANEL_WIDTH, io.DisplaySize.y),
        ImVec2(maxPanelWidth, io.DisplaySize.y));

    ImGuiWindowFlags inspectorFlags =
        ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoCollapse;

    // ウィンドウ名を変えると imgui.ini に保存した幅が使われなくなるので、名前は英語のままにする
    ImGui::Begin("Inspector", nullptr, inspectorFlags);

    // 下部のボタン領域を確保し、残りをタブに割り当てる
    // （高さを負で指定すると「下から◯ピクセル空ける」意味になる）
    const float footerHeight = ImGui::GetFrameHeightWithSpacing() * 2.0f + 24.0f;

    ImGui::BeginChild("InspectorBody", ImVec2(0.0f, -footerHeight));

    // 表示は日本語、### の後ろは識別名（表示の言葉を変えても動作に影響しない）
    if (ImGui::BeginTabBar("InspectorTabs"))
    {
        if (ImGui::BeginTabItem("通信###Network"))
        {
            DrawNetworkTab();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("プレイヤー###Player"))
        {
            DrawPlayerTab();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("グラフィック###Graphics"))
        {
            DrawGraphicsTab();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("ゲームUI###GameUI"))
        {
            DrawGameUITab();
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }

    ImGui::EndChild();

    // --- 下部固定: タブを切り替えても常に押せるアクション ---
    ImGui::Separator();

    if (ImGui::Button("姿勢と車の設定を保存", ImVec2(-1, 30)))
    {
        if (m_cameraComp && m_pAllOffset && m_pObjectTransforms)
        {
            GameConfig::SaveTransformConfig(m_savePath, m_cameraComp, *m_pAllOffset, *m_pObjectTransforms);
        }
        if (m_carController) m_carController->SaveConfig();
    }

    bool changeToStageEditor = false;
    if (ImGui::Button("ステージエディタを開く", ImVec2(-1, 26)))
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
        ImGui::TextDisabled("MultiplayerManager が設定されていません");
        return;
    }

    if (ImGui::CollapsingHeader("マルチプレイ・通信", ImGuiTreeNodeFlags_DefaultOpen))
    {
        const bool isOnline = m_multiplayerManager->IsOnlineMode();
        ImGui::Text("状態: %s", isOnline ? "オンライン（接続中）" : "オフライン（ソロ）");
        ImGui::Text("自分のID: %d", static_cast<int>(m_multiplayerManager->GetMyClientId()));
        ImGui::Text("部屋の人数: %d / %d",
            m_multiplayerManager->GetRoomMemberCount(),
            m_multiplayerManager->GetTargetPlayerCount());

        ImGui::Spacing();

        // 送信レート・時計合わせ・悪い回線の再現・先読み・計測・不正対策の確認
        m_multiplayerManager->DrawDebugGUI();

        ImGui::Spacing();
        const float currentPing = m_multiplayerManager->GetCurrentPing();

        // 往復時間に応じて色を変える（50ms未満なら緑、それ以上ならオレンジ）
        const ImVec4 pingColor = (currentPing < 50.0f) ? ImVec4(0.2f, 1.0f, 0.2f, 1.0f) : ImVec4(1.0f, 0.6f, 0.0f, 1.0f);
        ImGui::TextColored(pingColor, "往復時間 (RTT): %.1f ms", currentPing);

        ImGui::PushItemWidth(-1);
        // 縦軸は0〜100msで固定（超えるとグラフの上に突き抜ける）
        ImGui::PlotLines("##PingGraph",
            m_multiplayerManager->GetPingHistory(), MultiplayerManager::HISTORY_SIZE,
            m_multiplayerManager->GetPingHistoryOffset(),
            nullptr, 0.0f, 100.0f, ImVec2(0, 50));
        ImGui::PopItemWidth();

        ImGui::Spacing();
        ImGui::SeparatorText("他車");

        // 接続中の他車一覧
        const auto& networkCars = m_multiplayerManager->GetNetworkCars();
        if (ImGui::TreeNode("Remote Vehicles", "接続中の車 (%zu 台)", networkCars.size()))
        {
            for (const auto& [id, carPtr] : networkCars)
            {
                if (ImGui::TreeNode((void*)(intptr_t)id, "プレイヤー ID %d", id))
                {
                    ImGui::Text("位置: (%.1f, %.1f)", carPtr->GetPosX(), carPtr->GetPosZ());
                    ImGui::Text("速度: (%.2f, %.2f) /フレーム", carPtr->GetVelX(), carPtr->GetVelZ());
                    ImGui::Text("届いた時の古さ: %u ms", carPtr->GetLastPacketAgeMs());
                    ImGui::Text("進行度: %.2f 周", carPtr->GetRaceProgress());
                    ImGui::Text("ゴール: %s", carPtr->IsFinished() ? "済み" : "まだ");
                    ImGui::TreePop();
                }
            }
            ImGui::TreePop();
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