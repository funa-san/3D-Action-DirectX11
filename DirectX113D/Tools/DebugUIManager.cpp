#include "Tools/DebugUIManager.h"
#include "Game/Car/CarController.h"
#include "Engine/Graphics/Camera/Camera.h"
#include "Network/Session/MultiplayerManager.h"
#include "Game/RemoteCar/RemoteCarManager.h"
#include "Game/RemoteCar/RemoteCarSounds.h"
#include "Game/RemoteCar/RemoteCarCollision.h"
#include "Game/Config/GameConfig.h"
#include "Engine/Scene/SceneManager.h"
#include "Tools/StageEditorScene.h"
#include "Engine/Graphics/LightingManager.h"
#include "Engine/Graphics/Effect/PostProcess.h"
#include "Game/UI/GameSceneUI.h"
#include "Engine/Graphics/Effect/ParticleSystem.h"
#include "Engine/Graphics/Effect/TireMarkRenderer.h"
#include "Engine/Graphics/GraphicsConfig.h"
#include "Engine/Debug/LogConsole.h"
#include "Game/Bot/LocalBotManager.h"

#include <imgui.h>

DebugUIManager::DebugUIManager(const RaceDebugTargets& targets, TimeManager& time)
    : m_pDevice(targets.device)
    , m_carController(targets.carController)
    , m_camera(targets.camera)
    , m_pAllOffset(targets.allOffset)
    , m_pObjectTransforms(targets.objectTransforms)
    , m_savePath(targets.savePath)
    , m_multiplayerManager(targets.networkDevTools)
    , m_remoteCars(targets.remoteCars)
    , m_remoteCarSounds(targets.remoteCarSounds)
    , m_gameUI(targets.gameUI)
    , m_localBots(targets.localBots)
    , m_time(time)
{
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

void DebugUIManager::Draw()
{
    // 右側に固定したパネル（幅は左端のドラッグで変えられ、タイトル・ロビーと同じ幅を使う）
    m_editorPanels.BeginInspector("Inspector");

    // 下部のボタン領域を確保し、残りをタブに割り当てる
    // （高さを負で指定すると「下から◯ピクセル空ける」意味になる）
    const float footerHeight = ImGui::GetFrameHeightWithSpacing() * 2.0f + 24.0f;

    ImGui::BeginChild("InspectorBody", ImVec2(0.0f, -footerHeight));

    // 折り返しの位置はウィンドウごとの設定なので、子ウィンドウの中でももう一度決める（長い説明が右で切れない）
    ImGui::PushTextWrapPos(0.0f);

    // FPS とラップ（前はゲーム画面の左上に重ねていたが、順位表とかぶるので、パネルの一番上に移した）
    // 周回はゲーム画面の右上に出ているので、ここには出さない
    if (m_carController && ImGui::CollapsingHeader("FPS とラップ###FrameRate", ImGuiTreeNodeFlags_DefaultOpen))
    {
        ImGui::TextColored(ImVec4(1.0f, 1.0f, 1.0f, 1.0f), "FPS: %.0f", ImGui::GetIO().Framerate);

        // フレームレート非依存の検証用コントロール
        // ここを動かしても車の速度・他車の同期・ドリフトの挙動が
        // 一切変わらないことを実演できるようにしている
        {
            TimeManager& time = m_time;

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

        ImGui::Text("ラップ: %.2f 秒", m_carController->GetRaceData().GetCurrentLapTime());
        ImGui::SameLine();

        float bestTime = m_carController->GetRaceData().GetBestLapTime();
        if (bestTime < 9000.0f) {
            ImGui::TextColored(ImVec4(1.0f, 0.84f, 0.0f, 1.0f), "ベスト: %.2f 秒", bestTime);
        }
        else {
            ImGui::TextDisabled("ベスト: --.--");
        }
        ImGui::Spacing();
    }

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
        // ゲームの中の bot（走っている途中でも、bot ごとの回線を変えられる）
        if (m_localBots && ImGui::BeginTabItem("bot###Bot"))
        {
            m_localBots->DrawDebugGUI();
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

    ImGui::PopTextWrapPos();
    ImGui::EndChild();

    // --- 下部固定: タブを切り替えても常に押せるアクション ---
    ImGui::Separator();

    if (ImGui::Button("姿勢と車の設定を保存", ImVec2(-1, 30)))
    {
        if (m_camera && m_pAllOffset && m_pObjectTransforms)
        {
            GameConfig::SaveTransformConfig(m_savePath, m_camera, *m_pAllOffset, *m_pObjectTransforms);
        }
        if (m_camera)
        {
            CameraTuningFile::Save(CameraTuningFile::DEFAULT_PATH, m_camera->GetTuning(),
                m_camera->GetDistance(), m_camera->GetHeight());
        }
        if (m_carController) m_carController->SaveConfig();
        RemoteCarCollision::SaveTuning();
    }

    bool changeToStageEditor = false;
    if (ImGui::Button("ステージエディタを開く", ImVec2(-1, 26)))
    {
        changeToStageEditor = true;
    }

    m_editorPanels.EndInspector();

    // パネルの幅が決まったので、ゲーム画面の下に通信モニターを置く
    m_editorPanels.DrawBottomPanel("通信モニター", [this] { DrawBottomPanelContents(); });

    if (changeToStageEditor && m_pDevice)
    {
        SceneManager::Instance().ChangeScene(std::make_unique<StageEditorScene>(), m_pDevice);
    }
}

void DebugUIManager::DrawBottomPanelContents()
{
    // 走りながら見る数字（通信モニター）を先に、cout と同じ内容のログを後ろに置く
    if (ImGui::BeginTabBar("BottomPanelTabs"))
    {
        if (ImGui::BeginTabItem("ネットワーク###NetworkMonitor"))
        {
            if (m_multiplayerManager)
            {
                m_networkMonitor.Draw(*m_multiplayerManager, m_remoteCars, m_pAllOffset);
            }
            else
            {
                ImGui::TextDisabled("MultiplayerManager が設定されていません");
            }
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("ログ###Log"))
        {
            LogConsole::Instance().DrawContents();
            ImGui::EndTabItem();
        }
        // サーバーのコンソールに出ているログ（カウンターストライクのコンソールで、サーバーのメッセージを読むのと同じ）
        if (ImGui::BeginTabItem("サーバー###ServerLog"))
        {
            const bool isOnline = m_multiplayerManager && m_multiplayerManager->IsOnlineMode();
            m_serverLogPanel.DrawContents(isOnline ? &m_multiplayerManager->GetServerLog() : nullptr);
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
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

        // 送信レート・時計合わせ・悪い回線の再現・受信・不正対策の確認（通信の層）
        m_multiplayerManager->DrawDebugGUI();

        // 他車の先読みの切り替え・描く時刻・先読みのずれの計測（ゲーム側）
        if (m_remoteCars)
        {
            m_remoteCars->DrawDebugGUI();
        }

        // 他車の音（同期あり／なし）と BGM
        if (m_remoteCarSounds)
        {
            m_remoteCarSounds->DrawDebugGUI();
        }

        ImGui::Spacing();
        const float currentPing = m_multiplayerManager->GetCurrentPing();

        // 往復時間に応じて色を変える（50ms未満なら緑、それ以上ならオレンジ）
        const ImVec4 pingColor = (currentPing < 50.0f) ? ImVec4(0.2f, 1.0f, 0.2f, 1.0f) : ImVec4(1.0f, 0.6f, 0.0f, 1.0f);
        ImGui::TextColored(pingColor, "Ping: %.1f ms", currentPing);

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
        static const RemoteCarManager::CarMap s_noCars;
        const RemoteCarManager::CarMap& networkCars = m_remoteCars ? m_remoteCars->GetCars() : s_noCars;
        if (ImGui::TreeNode("Remote Vehicles", "接続中の車 (%zu 台)", networkCars.size()))
        {
            for (const auto& [id, remote] : networkCars)
            {
                if (ImGui::TreeNode((void*)(intptr_t)id, "プレイヤー ID %d", id))
                {
                    const RemoteCarDrive& car = *remote.drive;
                    ImGui::Text("位置: (%.1f, %.1f)", car.GetPosX(), car.GetPosZ());
                    ImGui::Text("速度: (%.2f, %.2f) /フレーム", car.GetVelX(), car.GetVelZ());
                    ImGui::Text("届いた時の古さ: %u ms", car.GetLastPacketAgeMs());
                    ImGui::Text("進行度: %.2f 周", car.GetRaceProgress());
                    ImGui::Text("ゴール: %s", car.IsFinished() ? "済み" : "まだ");
                    ImGui::TreePop();
                }
            }
            ImGui::TreePop();
        }
    }
}

void DebugUIManager::DrawPlayerTab()
{
    if (m_pAllOffset && ImGui::CollapsingHeader("車の姿勢（全体）", ImGuiTreeNodeFlags_DefaultOpen))
    {
        DrawInspectorVec3("位置", &m_pAllOffset->posX, 0.0f, 0.5f);
        DrawInspectorVec3("回転", &m_pAllOffset->rotX, 0.0f, 1.0f);
        DrawInspectorFloat("拡大率", &m_pAllOffset->scale, 0.01f, 10.0f, 0.01f);
    }

    // 見出しが二重になっていたので1つにまとめた（最初は閉じておく）
    if (m_camera && ImGui::CollapsingHeader("カメラ"))
    {
        DrawInspectorVec3("視点", &m_camera->GetEye().x, 0.0f, 1.0f);
        DrawInspectorVec3("注視点", &m_camera->GetTarget().x, 0.0f, 1.0f);
        DrawInspectorFloat("距離", &m_camera->GetDistance(), 50.0f, 1000.0f, 5.0f);
        DrawInspectorFloat("高さ", &m_camera->GetHeight(), 10.0f, 500.0f, 5.0f);

        if (ImGui::Button("初期値に戻す##Camera", ImVec2(-1, 24)))
        {
            m_camera->GetEye() = { 0.0f, 200.0f, -600.0f };
            m_camera->GetTarget() = { 0.0f, 0.0f, 0.0f };
        }

        DrawCameraTuning();
    }

    if (m_carController && ImGui::CollapsingHeader("車の挙動", ImGuiTreeNodeFlags_DefaultOpen))
    {
        m_carController->DrawDebugGUI();

        // 車同士の弾かれ方（他車に触れた時だけ効く。下の保存ボタンか「姿勢と車の設定を保存」で car_collision.json に書く）
        RemoteCarCollision::Tuning& knock = RemoteCarCollision::GetTuning();
        ImGui::SeparatorText("車同士の弾かれ方");
        ImGui::TextDisabled("横の弾きが 5 を超えると、滑りながら離れていく");
        ImGui::PushItemWidth(ImGui::GetContentRegionAvail().x * 0.55f);
        ImGui::SliderFloat("近づく速さの倍率", &knock.restitution, 0.0f, 4.0f);
        ImGui::SliderFloat("いつも足す弾き", &knock.baseKnock, 0.0f, 20.0f);
        ImGui::PopItemWidth();

        // 当たり判定の箱（自分の画面の判定にだけ効く）
        ImGui::SeparatorText("車同士の当たり判定");
        ImGui::Checkbox("判定の箱を表示", &knock.isBoxVisible);
        ImGui::TextDisabled("緑：自車　水色：他車　赤：当たった");
        ImGui::PushItemWidth(ImGui::GetContentRegionAvail().x * 0.55f);
        ImGui::SliderFloat("前後の半分", &knock.halfLength, 20.0f, 300.0f);
        ImGui::SliderFloat("左右の半分", &knock.halfWidth, 20.0f, 200.0f);
        ImGui::SliderFloat("他車の余白", &knock.remoteMargin, -50.0f, 100.0f);
        ImGui::PopItemWidth();
        if (ImGui::Button("大きさを初期値に戻す##CarBox"))
        {
            const RemoteCarCollision::Tuning defaults;
            knock.halfLength = defaults.halfLength;
            knock.halfWidth = defaults.halfWidth;
            knock.remoteMargin = defaults.remoteMargin;
        }
        ImGui::SameLine();
        if (ImGui::Button("弾かれ方と大きさを保存##CarBox"))
        {
            m_collisionSaveResult = RemoteCarCollision::SaveTuning() ? "保存しました" : "保存できませんでした";
        }
        if (!m_collisionSaveResult.empty())
        {
            ImGui::TextDisabled("%s（%s）", m_collisionSaveResult.c_str(), RemoteCarCollision::TUNING_PATH);
        }
    }
}

void DebugUIManager::DrawCameraTuning()
{
    CameraTuning& tuning = m_camera->GetTuning();

    // 今の効き（走りながら、どの状態がどれだけ効いているかを見て調整する）
    ImGui::Spacing();
    ImGui::SeparatorText("今の値");
    ImGui::Text("加速の効き %.2f　曲がる速さ %.0f 度/秒　ダッシュの効き %.2f",
        m_camera->GetSpeedRatio(), m_camera->GetCarYawRateDeg(), m_camera->GetBoostBlend());
    ImGui::Text("距離 %.0f　画角 %.1f 度　斜めの角度 %.1f 度", m_camera->GetCurrentDistance(),
        m_camera->GetCurrentFovDeg(), m_camera->GetCornerYawDeg());

    ImGui::SeparatorText("通常");
    DrawInspectorFloat("画角（度）", &tuning.fovDeg, 20.0f, 100.0f);
    DrawInspectorFloat("注視点の高さ", &tuning.lookHeightRatio, 0.0f, 1.5f);
    DrawInspectorFloat("真後ろへの時間(秒)", &tuning.yawSmoothTime, 0.05f, 2.0f);
    DrawInspectorFloat("画角の追従", &tuning.fovFollow, 0.005f, 1.0f);

    ImGui::SeparatorText("加速");
    DrawInspectorFloat("引く距離", &tuning.pullbackMax, 0.0f, 1000.0f);
    DrawInspectorFloat("引き始め", &tuning.pullbackStartRatio, 0.0f, 0.95f);
    DrawInspectorFloat("最大になる速さ", &tuning.pullbackFullSpeed, 5.0f, 150.0f);
    DrawInspectorFloat("距離の追従", &tuning.distanceFollow, 0.005f, 1.0f);
    DrawInspectorFloat("広げる画角", &tuning.speedFovAdd, -20.0f, 40.0f);

    ImGui::SeparatorText("曲がる（斜め後ろから側面を見る）");
    DrawInspectorFloat("斜めの角度", &tuning.cornerYawDeg, -45.0f, 45.0f);
    DrawInspectorFloat("最大の曲がる速さ", &tuning.cornerFullYawRateDeg, 10.0f, 360.0f);
    DrawInspectorFloat("斜めになる時間(秒)", &tuning.cornerSmoothTime, 0.05f, 2.0f);

    ImGui::SeparatorText("ダッシュ（アイテム）");
    DrawInspectorFloat("足す距離", &tuning.boostDistanceAdd, -300.0f, 600.0f);
    DrawInspectorFloat("足す高さ", &tuning.boostHeightAdd, -200.0f, 300.0f);
    DrawInspectorFloat("ダッシュの画角", &tuning.boostFovAdd, -20.0f, 40.0f);
    DrawInspectorFloat("効き始め", &tuning.boostFollowIn, 0.005f, 1.0f);
    DrawInspectorFloat("戻り", &tuning.boostFollowOut, 0.005f, 1.0f);

    ImGui::Spacing();
    const float half = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
    if (ImGui::Button("camera.json に保存", ImVec2(half, 24)))
    {
        CameraTuningFile::Save(CameraTuningFile::DEFAULT_PATH, tuning,
            m_camera->GetDistance(), m_camera->GetHeight());
    }
    ImGui::SameLine();
    if (ImGui::Button("camera.json から読む", ImVec2(half, 24)))
    {
        CameraTuningFile::Load(CameraTuningFile::DEFAULT_PATH, tuning,
            m_camera->GetDistance(), m_camera->GetHeight());
    }
    if (ImGui::Button("動き方を既定値に戻す", ImVec2(-1, 24)))
    {
        tuning = CameraTuning{};
    }
}

void DebugUIManager::DrawGraphicsTab()
{
    if (ImGui::CollapsingHeader("ライティング", ImGuiTreeNodeFlags_DefaultOpen))
    {
        LightingManager::Instance().DrawDebugGUI();
    }

    if (ImGui::CollapsingHeader("ポストプロセス", ImGuiTreeNodeFlags_DefaultOpen))
    {
        if (auto* pp = PostProcessAccess::Get())
        {
            pp->DrawDebugGUI();
        }
    }

    if (ImGui::CollapsingHeader("タイヤスモーク", ImGuiTreeNodeFlags_DefaultOpen))
    {
        ParticleSystem::Instance().DrawDebugGUI();
    }

    if (ImGui::CollapsingHeader("タイヤ痕", ImGuiTreeNodeFlags_DefaultOpen))
    {
        TireMarkRenderer::Instance().DrawDebugGUI();
    }

    // スモークはレース中にしか見られないので、その場で保存できるようにする
    ImGui::Spacing();
    if (ImGui::Button("グラフィックの設定をJSONに保存", ImVec2(-1, 30)))
    {
        GraphicsConfig::Save("Asset/Config/graphics.json");
    }
}

void DebugUIManager::DrawGameUITab()
{
    if (!m_gameUI)
    {
        ImGui::TextDisabled("GameSceneUI が設定されていません");
        return;
    }

    m_gameUIEditor.Draw(*m_gameUI);
}