#include "Game/Bot/LocalBotManager.h"
#include "Network/Session/ILobbyNetwork.h"
#include "Engine/Platform/NetworkClock.h"
#include "Network/Session/NetworkConfig.h"
#include "Domain/Car/CarPhysics.h"
#include "Game/Stage/StageManager.h"

#include <imgui.h>
#include <algorithm>
#include <utility>

bool LocalBotManager::IsMeInRoom() const
{
    return m_network && m_network->IsOnlineMode() && m_network->IsInRoom();
}

void LocalBotManager::Update()
{
    if (m_bots.empty()) return;

    // 自分が部屋を出た・切断した・別の部屋に移ったら、bot も外す（bot だけ部屋に残さない）
    if (!IsMeInRoom() || m_network->GetMyRoomId() != m_roomId)
    {
        RemoveAll();
        return;
    }

    const uint32_t nowMs = NetworkClock::NowMs();
    const BotCourseLine* course = m_course ? &*m_course : nullptr;
    const LocalBot* target = GetTarget();
    for (const std::unique_ptr<LocalBot>& bot : m_bots)
    {
        bot->SetSoundCheckRole(!m_isSoundCheck ? SoundCheckRole::None
            : (bot.get() == target) ? SoundCheckRole::Cue : SoundCheckRole::Quiet);
        bot->Update(nowMs, course);
    }
}

const LocalBot* LocalBotManager::GetTarget() const
{
    if (m_bots.empty()) return nullptr;
    return m_bots[(m_targetIndex < m_bots.size()) ? m_targetIndex : 0].get();
}

void LocalBotManager::SelectNextTarget()
{
    m_targetIndex = (m_targetIndex + 1 < m_bots.size()) ? m_targetIndex + 1 : 0;
}

void LocalBotManager::SetTargetSettings(const LocalBotSettings& settings)
{
    if (m_bots.empty()) return;
    m_bots[(m_targetIndex < m_bots.size()) ? m_targetIndex : 0]->SetSettings(settings);
}

void LocalBotManager::SetCourse(const StageManager& stage)
{
    // 値だけを写す（bot はシーンをまたいで走るので、シーンの StageManager を指さない）
    const int count = stage.GetTotalPointsCount();
    std::vector<DirectX::XMFLOAT3> points;
    points.reserve(static_cast<size_t>((std::max)(count, 0)));
    for (int i = 0; i < count; ++i)
    {
        points.push_back(stage.GetCenterPoint(i));
    }

    std::array<BotStartPose, BotCourseLine::GRID_COUNT> starts{};
    for (int i = 0; i < BotCourseLine::GRID_COUNT; ++i)
    {
        DirectX::XMFLOAT3 rot;
        stage.GetStartPosition(i, starts[i].pos, rot);
        starts[i].rotYDeg = rot.y;
    }

    m_course = BotCourseLine(std::move(points), stage.GetGoalLineIndex(), starts);
}

const LocalBot* LocalBotManager::FindByClientId(uint8_t clientId) const
{
    for (const auto& bot : m_bots)
    {
        // 入室前の bot は ID が決まっていない（0）ので、部屋に入れたものだけ比べる
        if (bot && bot->IsInRoom() && bot->GetClientId() == clientId) return bot.get();
    }
    return nullptr;
}

const LocalBot* LocalBotManager::FindByNumber(int number) const
{
    for (const auto& bot : m_bots)
    {
        if (bot && bot->GetNumber() == number) return bot.get();
    }
    return nullptr;
}

bool LocalBotManager::CanAddBot() const
{
    if (!IsMeInRoom() || m_network->IsGameStarted()) return false;
    if (static_cast<int>(m_bots.size()) >= MAX_BOTS) return false;

    // 部屋の人数には、入室の返事を待っている bot はまだ入っていない
    int entering = 0;
    for (const std::unique_ptr<LocalBot>& bot : m_bots)
    {
        if (!bot->IsInRoom() && !bot->HasFailed()) ++entering;
    }
    return m_network->GetRoomMemberCount() + entering < ILobbyNetwork::ROOM_CAPACITY;
}

void LocalBotManager::AddBot()
{
    if (!CanAddBot()) return;

    // 別の部屋の bot が残っていれば外す（bot は、自分と同じ部屋にだけ入れる）
    const uint8_t myRoomId = m_network->GetMyRoomId();
    if (m_roomId != myRoomId) RemoveAll();
    m_roomId = myRoomId;

    // 接続先と車の性能は、自分と同じファイルから読む（性能が違うと、サーバーが部屋に入れない）
    const NetworkConfig config = NetworkConfig::LoadOrDefault("Asset/Config/network.json");
    CarPhysicsParams carParams;
    CarPhysics::LoadParams(CarPhysics::CONFIG_PATH, carParams);

    auto bot = std::make_unique<LocalBot>(m_nextNumber++, m_roomId, DefaultSettings(static_cast<int>(m_bots.size())), carParams, config);
    bot->Start(); // つながらなくても一覧に残し、理由を出す
    m_bots.push_back(std::move(bot));
}

void LocalBotManager::RemoveAll()
{
    for (const std::unique_ptr<LocalBot>& bot : m_bots)
    {
        bot->Disconnect();
    }
    m_bots.clear();
    m_roomId = NO_ROOM;
    m_nextNumber = 1;
}

LocalBotSettings LocalBotManager::DefaultSettings(int slot)
{
    // 1台目は良い回線、2台目は普通の回線、3台目は悪い回線。速さも少しずつ変えて、並んだまま走らないようにする
    // （最高速 100% で1周 約21秒、95% で約22秒、90% で約22.5秒。ゲームの外で本物のコースと物理で走らせて測った値）
    LocalBotSettings settings;
    switch (slot)
    {
    case 0:
        settings.delayMs = 0;   settings.jitterMs = 0;  settings.lossPercent = 0.0f;  settings.speedPercent = 100.0f;
        break;
    case 1:
        settings.delayMs = 100; settings.jitterMs = 20; settings.lossPercent = 2.0f;  settings.speedPercent = 95.0f;
        break;
    default:
        settings.delayMs = 250; settings.jitterMs = 50; settings.lossPercent = 10.0f; settings.speedPercent = 90.0f;
        break;
    }
    return settings;
}

void LocalBotManager::DrawDebugGUI()
{
    // レースが始まったか（窓口がまだ無ければ、始まっていない扱い）
    const bool isGameStarted = m_network && m_network->IsGameStarted();

    ImGui::TextWrapped("PC1台で、自分を入れて最大4人で走るための bot です。"
        "bot は本物のクライアントと同じ通信で、自分のいる部屋に入ります。"
        "遅延・揺れ・ロスは bot が送る座標に掛かります（bot ごとに違う回線の相手になります）。"
        "「ずる」は入室した後に性能を書き換えた想定で、サーバーが見つけるとその bot の座標を中継しなくなります。");
    ImGui::TextDisabled("部屋で：X / X ボタン 1台足す　Y / Y ボタン 全部外す（開発用の画面が無くても使える）");
    ImGui::TextDisabled("いつでも：F7 bot の視点のウィンドウ　レース中：F6 音の同期の確認　F8 見る bot を変える");
    ImGui::Spacing();

    if (!IsMeInRoom())
    {
        ImGui::TextDisabled("マルチで部屋に入ると、bot を足せます（サーバーを起動しておく）");
    }

    ImGui::BeginDisabled(!CanAddBot());
    if (ImGui::Button("bot を1台足す"))
    {
        AddBot();
    }
    ImGui::EndDisabled();

    if (!m_bots.empty())
    {
        ImGui::SameLine();
        ImGui::BeginDisabled(isGameStarted);
        if (ImGui::Button("全部外す"))
        {
            RemoveAll();
        }
        ImGui::EndDisabled();
    }

    if (isGameStarted)
    {
        ImGui::TextDisabled("レース中は足したり外したりできません（回線の設定は変えられます）");
    }

    // 外すのは、一覧を回し終わってから（回している途中で消すと、次の bot を飛ばす）
    int removeIndex = -1;
    for (size_t i = 0; i < m_bots.size(); ++i)
    {
        ImGui::PushID(static_cast<int>(i));
        if (DrawBot(*m_bots[i]) && !isGameStarted)
        {
            removeIndex = static_cast<int>(i);
        }
        ImGui::PopID();
    }

    if (removeIndex >= 0)
    {
        m_bots[removeIndex]->Disconnect();
        m_bots.erase(m_bots.begin() + removeIndex);
        if (m_bots.empty()) RemoveAll();
    }
}

bool LocalBotManager::DrawBot(LocalBot& bot)
{
    const LocalBotStatus status = bot.GetStatus();

    ImGui::Separator();
    if (status.failure.empty())
    {
        ImGui::Text("bot %d（ID %d）：%s", bot.GetNumber(), static_cast<int>(status.clientId), status.phaseText);
    }
    else
    {
        ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), "bot %d：%s", bot.GetNumber(), status.failure.c_str());
    }

    if (status.gridIndex >= 0)
    {
        ImGui::Text("%dP・進行度 %.2f 周・速さ %.1f", status.gridIndex + 1, status.raceProgress, status.speed);
    }
    ImGui::Text("往復 %s・送った %llu・捨てた %llu・遅らせ中 %zu",
        (status.rttMs >= 0) ? (std::to_string(status.rttMs) + " ms").c_str() : "-",
        static_cast<unsigned long long>(status.carUpdatesSent),
        static_cast<unsigned long long>(status.carUpdatesDropped),
        status.carUpdatesQueued);

    // 回線の設定（動かした時だけ反映する）
    LocalBotSettings settings = bot.GetSettings();
    bool changed = false;
    ImGui::PushItemWidth(ImGui::GetContentRegionAvail().x * 0.55f);
    changed |= ImGui::SliderInt("遅延", &settings.delayMs, 0, 500, "%d ms");
    changed |= ImGui::SliderInt("揺れ", &settings.jitterMs, 0, 200, "%d ms");
    changed |= ImGui::SliderFloat("ロス", &settings.lossPercent, 0.0f, 50.0f, "%.0f %%");
    changed |= ImGui::SliderFloat("速さ", &settings.speedPercent, 30.0f, 100.0f, "%.0f %%");

    // ずる（サーバーが計算し直して見つけるかを確かめる。見つかると、自分の画面でこの bot が止まって見える）
    static const char* const CHEAT_NAMES[] = { "しない", "最高速と加速 x1.2", "加速 x2", "曲がる速さ x2", "ダッシュし放題", "ダートで減速しない" };
    int cheat = static_cast<int>(settings.cheat);
    if (ImGui::Combo("ずる", &cheat, CHEAT_NAMES, IM_ARRAYSIZE(CHEAT_NAMES)))
    {
        settings.cheat = static_cast<BotCheat>(cheat);
        changed = true;
    }
    ImGui::PopItemWidth();
    if (changed) bot.SetSettings(settings);

    return ImGui::SmallButton("この bot を外す");
}

const LocalBot* LocalBotManager::GetBotAt(int index) const
{
    return (index >= 0 && index < GetBotCount()) ? m_bots[static_cast<size_t>(index)].get() : nullptr;
}
