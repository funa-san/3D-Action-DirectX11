#include "Game/RemoteCar/SoundCheckPanel.h"
#include "Engine/Audio/ISoundPlayer.h"
#include "Game/Bot/LocalBotManager.h"

#include <imgui.h>

namespace
{
    using SyncMode = RemoteCarSounds::SyncMode;

    constexpr ImU32 ACCEL_COLOR = IM_COL32(255, 160, 50, 255);  ///< アクセル音（bot の視点のランプと同じ色）
    constexpr ImU32 CURVE_COLOR = IM_COL32(70, 200, 255, 255);  ///< ドリフト音（同上）
    constexpr ImU32 LANE_COLOR = IM_COL32(40, 40, 46, 255);
    constexpr ImU32 PLAYING_COLOR = IM_COL32(255, 255, 255, 255);
    constexpr ImU32 START_LINE_COLOR = IM_COL32(255, 255, 255, 150);

    constexpr float LABEL_WIDTH = 130.0f;
    constexpr float BAR_HEIGHT = 22.0f; ///< 1つの音の高さ（1つの鳴らし方に、アクセルとドリフトの2段）
    constexpr float LANE_GAP = 8.0f;
}

void SoundCheckPanel::SetEnabled(bool isEnabled, LocalBotManager& bots, RemoteCarSounds& sounds, ISoundPlayer& player)
{
    if (m_isEnabled == isEnabled) return;
    m_isEnabled = isEnabled;
    m_samples.clear();
    m_carId.reset();
    bots.SetSoundCheck(isEnabled);

    if (isEnabled)
    {
        m_wasBgmEnabled = player.IsBgmEnabled();
        player.SetBgmEnabled(false);
    }
    else
    {
        player.SetBgmEnabled(m_wasBgmEnabled);
        sounds.SetSoloCar(std::nullopt);
    }
}

void SoundCheckPanel::SelectCar(const LocalBotManager& bots, RemoteCarSounds& sounds)
{
    if (!m_isEnabled) return;

    const LocalBot* bot = bots.GetTarget();
    const std::optional<uint8_t> carId = (bot && bot->IsInRoom()) ? std::optional<uint8_t>(bot->GetClientId()) : std::nullopt;

    // 別の bot に替えたら、前の bot の音量は捨てる（1つのグラフに混ぜない）
    if (carId != m_carId) m_samples.clear();
    m_carId = carId;
    sounds.SetSoloCar(carId);
}

void SoundCheckPanel::Record(const RemoteCarSounds& sounds, uint32_t nowMs)
{
    if (!m_isEnabled || !m_carId) return;

    Sample sample;
    sample.timeMs = nowMs;
    for (size_t i = 0; i < MODE_COUNT; ++i)
    {
        sample.volumes[i] = sounds.GetVolumes(*m_carId, static_cast<SyncMode>(i));
    }

    // 本当の音が上がり始めたフレームに印を付ける（下がっている途中から、また上がった時も）
    if (!m_samples.empty())
    {
        constexpr size_t TRUTH = static_cast<size_t>(SyncMode::Truth);
        const auto isRising = [this](float RemoteCarSounds::Volumes::* voice, float now)
        {
            const float last = m_samples.back().volumes[TRUTH].*voice;
            const float before = (m_samples.size() >= 2) ? m_samples[m_samples.size() - 2].volumes[TRUTH].*voice : last;
            return now > last && last <= before;
        };
        sample.isAccelStart = isRising(&RemoteCarSounds::Volumes::accel, sample.volumes[TRUTH].accel);
        sample.isCurveStart = isRising(&RemoteCarSounds::Volumes::curve, sample.volumes[TRUTH].curve);
    }
    m_samples.push_back(sample);

    while (nowMs - m_samples.front().timeMs > HISTORY_MS) m_samples.pop_front();
}

void SoundCheckPanel::DrawTimeline(SyncMode playing) const
{
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    const float left = origin.x + LABEL_WIDTH;
    const float width = (std::max)(ImGui::GetContentRegionAvail().x - LABEL_WIDTH, 50.0f);
    const float laneHeight = BAR_HEIGHT * 2.0f;

    const uint32_t newestMs = m_samples.empty() ? 0 : m_samples.back().timeMs;
    const auto toX = [&](uint32_t timeMs)
    {
        return left + width * (1.0f - static_cast<float>(newestMs - timeMs) / static_cast<float>(HISTORY_MS));
    };

    // 上から 本当の音・同期あり・同期なし（正解を一番上に置いて、下の2つを見比べる）
    constexpr std::array<SyncMode, MODE_COUNT> LANES = { SyncMode::Truth, SyncMode::Synced, SyncMode::Raw };
    for (size_t lane = 0; lane < LANES.size(); ++lane)
    {
        const SyncMode mode = LANES[lane];
        const float top = origin.y + static_cast<float>(lane) * (laneHeight + LANE_GAP);
        draw->AddRectFilled({ left, top }, { left + width, top + laneHeight }, LANE_COLOR);
        draw->AddText({ origin.x, top + 4.0f }, ImGui::GetColorU32(ImGuiCol_Text), RemoteCarSounds::ToName(mode));
        if (mode == playing)
        {
            draw->AddText({ origin.x, top + 22.0f }, ImGui::GetColorU32(ImGuiCol_TextDisabled), "今鳴っている音");
            draw->AddRect({ left, top }, { left + width, top + laneHeight }, PLAYING_COLOR);
        }

        for (size_t i = 1; i < m_samples.size(); ++i)
        {
            const float x0 = toX(m_samples[i - 1].timeMs);
            const float x1 = toX(m_samples[i].timeMs);
            const RemoteCarSounds::Volumes& volumes = m_samples[i].volumes[static_cast<size_t>(mode)];
            const float accelBottom = top + BAR_HEIGHT;
            const float curveBottom = top + laneHeight;
            if (volumes.accel > 0.0f) draw->AddRectFilled({ x0, accelBottom - (BAR_HEIGHT - 2.0f) * volumes.accel }, { x1, accelBottom }, ACCEL_COLOR);
            if (volumes.curve > 0.0f) draw->AddRectFilled({ x0, curveBottom - (BAR_HEIGHT - 2.0f) * volumes.curve }, { x1, curveBottom }, CURVE_COLOR);
        }
    }

    // 本当の音が鳴り始めた瞬間を、3つを貫く縦線にする
    const float totalHeight = static_cast<float>(MODE_COUNT) * (laneHeight + LANE_GAP) - LANE_GAP;
    for (const Sample& sample : m_samples)
    {
        if (!sample.isAccelStart && !sample.isCurveStart) continue;
        const float x = toX(sample.timeMs);
        draw->AddLine({ x, origin.y }, { x, origin.y + totalHeight }, START_LINE_COLOR);
    }

    ImGui::Dummy({ LABEL_WIDTH + width, totalHeight });
}

bool SoundCheckPanel::Draw(LocalBotManager& bots, RemoteCarSounds& sounds)
{
    if (!m_isEnabled) return true;

    bool isOpen = true;
    ImGui::SetNextWindowPos(ImVec2(16.0f, 250.0f), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(620.0f, 430.0f), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("音の同期の確認 [F6]###SoundCheck", &isOpen, ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoFocusOnAppearing))
    {
        ImGui::End();
        return isOpen;
    }

    const LocalBot* bot = bots.GetTarget();
    if (!bot)
    {
        ImGui::TextWrapped("bot がいません。マルチの部屋で bot を足してからレースを始めると、確認できます。");
        ImGui::End();
        return isOpen;
    }

    // どの bot を聞いているか
    ImGui::Text("bot %d の音だけを鳴らしています（%s）", bot->GetNumber(), bot->GetStatus().phaseText);
    if (bots.GetBotCount() > 1)
    {
        ImGui::SameLine();
        if (ImGui::SmallButton("次の bot [F8]")) bots.SelectNextTarget();
    }

    // 鳴らす音
    int mode = static_cast<int>(sounds.GetSyncMode());
    ImGui::TextUnformatted("鳴らす音 [F4]");
    ImGui::SameLine();
    ImGui::RadioButton("同期あり", &mode, static_cast<int>(SyncMode::Synced));
    ImGui::SameLine();
    ImGui::RadioButton("同期なし", &mode, static_cast<int>(SyncMode::Raw));
    ImGui::SameLine();
    ImGui::RadioButton("本当の音", &mode, static_cast<int>(SyncMode::Truth));
    sounds.SetSyncMode(static_cast<SyncMode>(mode));

    // 回線の遅れ（遅れが無いと、3つの音に差が出ない）
    LocalBotSettings settings = bot->GetSettings();
    bool isChanged = false;
    ImGui::SetNextItemWidth(200.0f);
    isChanged |= ImGui::SliderInt("遅延", &settings.delayMs, 0, 500, "%d ms");
    for (const int delayMs : { 0, 100, 200, 300 })
    {
        ImGui::SameLine();
        if (ImGui::SmallButton(std::to_string(delayMs).c_str()))
        {
            settings.delayMs = delayMs;
            isChanged = true;
        }
    }
    if (isChanged) bots.SetTargetSettings(settings);
    if (settings.delayMs == 0) ImGui::TextDisabled("遅延が 0 だと差がほとんど出ません。200 などにすると違いが分かります");

    ImGui::Separator();
    ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(ACCEL_COLOR), "■ アクセル音");
    ImGui::SameLine();
    ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(CURVE_COLOR), "■ ドリフト音");
    ImGui::SameLine();
    ImGui::TextDisabled("縦線 = 本当の音が鳴り始めた瞬間");
    DrawTimeline(sounds.GetSyncMode());

    ImGui::Separator();
    sounds.DrawLagStats();

    ImGui::End();
    return isOpen;
}
