#include "Game/RemoteCar/RemoteCarSounds.h"
#include "Game/Car/CarSoundMix.h"

#include <algorithm>
#include <cmath>
#include <utility>
#include <imgui.h>

namespace
{
    constexpr size_t SYNCED = static_cast<size_t>(RemoteCarSounds::SyncMode::Synced);
    constexpr size_t RAW = static_cast<size_t>(RemoteCarSounds::SyncMode::Raw);
    constexpr size_t TRUTH = static_cast<size_t>(RemoteCarSounds::SyncMode::Truth);
}

const char* RemoteCarSounds::ToName(SyncMode mode)
{
    switch (mode)
    {
    case SyncMode::Synced: return "同期あり";
    case SyncMode::Raw:    return "同期なし";
    case SyncMode::Truth:  return "本当の音（bot）";
    }
    return "";
}

void RemoteCarSounds::Advance(VolumeTrack& track, bool isDriving, const CarInputState& input, float forwardSpeed, float dt, float lateSec)
{
    using namespace CarSoundMix;

    // 鳴らす音量は本来の音量を追う。下がる時はそのまま、上がる時は ONSET_RISE_PER_SEC より速くしない
    const auto follow = [dt](float played, float level)
    {
        return (std::min)(level, played + ONSET_RISE_PER_SEC * dt);
    };

    if (!isDriving)
    {
        track.hasInput = false;
        track.accelLevel = Fade(track.accelLevel, false, 0.0f, STOP_FADE_PER_SEC, dt);
        track.curveLevel = Fade(track.curveLevel, false, 0.0f, STOP_FADE_PER_SEC, dt);
        track.accel = follow(track.accel, track.accelLevel);
        track.curve = follow(track.curve, track.curveLevel);
        return;
    }

    const bool isAccelInput = IsAccelPressed(input);
    const bool isDriftInput = input.handbrake && std::abs(input.turn) > DRIFT_MIN_TURN;

    // 操作が変わったのが届いたら、届くまでに遅れた分だけ音を先に進める（同期ありだけ。ほかは lateSec が 0）
    const float late = track.hasInput ? lateSec : 0.0f;
    const float accelDt = dt + ((isAccelInput != track.wasAccelInput) ? late : 0.0f);
    const float curveDt = dt + ((isDriftInput != track.wasDriftInput) ? late : 0.0f);
    track.hasInput = true;
    track.wasAccelInput = isAccelInput;
    track.wasDriftInput = isDriftInput;

    track.accelLevel = Fade(track.accelLevel, isAccelInput, ACCEL_FADE_IN_PER_SEC, ACCEL_FADE_OUT_PER_SEC, accelDt);
    track.curveLevel = Fade(track.curveLevel, IsDrifting(forwardSpeed, input), CURVE_FADE_IN_PER_SEC, CURVE_FADE_OUT_PER_SEC, curveDt);
    track.accel = follow(track.accel, track.accelLevel);
    track.curve = follow(track.curve, track.curveLevel);
}

void RemoteCarSounds::Update(const RemoteCarManager::CarMap& cars, const Listener& listener, float dt,
    uint32_t nowMs, uint32_t displayMs, const TruthSource& truth)
{
    using namespace CarSoundMix;
    m_lastNowMs = nowMs;
    m_hasTruth = false;

    // 画面の他車は「今」より少し前（1ステップ）の時刻で描いている。遅れの分だけ先に進める時も、その時刻までにする
    const int32_t displayBehindMs = (std::max)(0, static_cast<int32_t>(nowMs - displayMs));

    // いなくなった車（退出した人）の音を消す
    for (auto it = m_voices.begin(); it != m_voices.end();)
    {
        if (cars.find(it->first) == cars.end())
        {
            Destroy(it->second);
            m_lagMeter.ForgetCar(it->first);
            it = m_voices.erase(it);
        }
        else
        {
            ++it;
        }
    }

    for (const auto& [id, car] : cars)
    {
        if (!car.drive) continue;
        const RemoteCarDrive& drive = *car.drive;

        // 初めて見る車なら、音源を作る（音量 0 で鳴らし始め、あとは大きさだけ変える）
        auto [it, isNew] = m_voices.try_emplace(id);
        CarVoice& voice = it->second;
        if (isNew)
        {
            voice.accel = m_sound.CreateEmitter(SOUND_LABEL::AcceleratorSE);
            voice.curve = m_sound.CreateEmitter(SOUND_LABEL::CurveSE);
        }

        // 走っている間だけ、自車と同じ条件で鳴らす。ゴールした車・通信が途絶えた車は消していく
        const bool isDriving = m_isEnabled && !drive.IsFinished() && !drive.IsTimeout();
        const CarInputState& input = drive.GetLatestInput();

        // 同期あり：画面に描いている位置と速さ（先読みして、自車と同じ時刻に合わせてある）
        // 操作が変わったのが届いたら、届くまでに遅れた分だけ音を先に進める（相手はその分だけ前から踏んでいた）
        // 届いた時の古さは「今」から測っているので、画面の時刻が遅れている分を引く（引かないと、画面の車より早く鳴る）
        const int32_t lateMs = (std::max)(0, static_cast<int32_t>(drive.GetLastPacketAgeMs()) - displayBehindMs);
        const float lateSec = (std::min)(static_cast<float>(lateMs) / 1000.0f, MAX_CATCH_UP_SEC);
        Advance(voice.tracks[SYNCED], isDriving, input, drive.GetForwardSpeed(), dt, lateSec);

        // 同期なし：届いたままの位置と速さ（遅れの分だけ後ろ）。届いた瞬間から変え始める
        const RemoteMotion& received = drive.GetReceivedMotion();
        const float receivedSpeed = ForwardSpeed(received.velX / RemotePrediction::FRAMES_PER_SEC,
            received.velZ / RemotePrediction::FRAMES_PER_SEC, received.yawDeg);
        Advance(voice.tracks[RAW], isDriving, input, receivedSpeed, dt, 0.0f);

        // 本当の音：bot の本当の操作と速さ（遅れが 0 の時の正解）
        const std::optional<TrueDrive> trueDrive = truth ? truth(id) : std::nullopt;
        if (trueDrive)
        {
            m_hasTruth = true;
            Advance(voice.tracks[TRUTH], m_isEnabled && trueDrive->isRacing, trueDrive->input, trueDrive->forwardSpeed, dt, 0.0f);

            // 本当の音と比べて、同期あり・同期なしが何 ms 遅れて鳴ったかを測る
            const VolumeTrack& t = voice.tracks[TRUTH];
            for (auto [track, index] : { std::pair{ SoundLagMeter::Track::Synced, SYNCED }, std::pair{ SoundLagMeter::Track::Raw, RAW } })
            {
                m_lagMeter.Observe(id, SoundLagMeter::Voice::Accel, track, t.accel, voice.tracks[index].accel, nowMs);
                m_lagMeter.Observe(id, SoundLagMeter::Voice::Curve, track, t.curve, voice.tracks[index].curve, nowMs);
            }
        }

        // 鳴らすのは選んでいる1つ（本当の音が分からない人の相手は、同期ありで鳴らす）。音の出る位置も、その鳴らし方に合わせる
        size_t playIndex = SYNCED;
        float posX = drive.GetPosX();
        float posZ = drive.GetPosZ();
        if (m_syncMode == SyncMode::Raw)
        {
            playIndex = RAW;
            posX = received.posX;
            posZ = received.posZ;
        }
        else if (m_syncMode == SyncMode::Truth && trueDrive)
        {
            playIndex = TRUTH;
            posX = trueDrive->posX;
            posZ = trueDrive->posZ;
        }
        const VolumeTrack& play = voice.tracks[playIndex];

        // 自車からの距離と左右（1台だけを聞いている時は、その車だけを真ん中から同じ大きさで鳴らす）
        Spatial spatial;
        if (!m_soloCar) spatial = ComputeSpatial(listener.posX, listener.posZ, listener.yawDeg, posX, posZ);
        else if (*m_soloCar == id) spatial.volume = 1.0f;
        const float gain = spatial.volume * REMOTE_GAIN;
        m_sound.SetEmitter(voice.accel, play.accel * ACCEL_MAX_VOLUME * gain, spatial.pan);
        m_sound.SetEmitter(voice.curve, play.curve * CURVE_MAX_VOLUME * gain, spatial.pan);
    }
}

void RemoteCarSounds::SetSoloCar(std::optional<uint8_t> carId)
{
    if (m_soloCar == carId) return;
    m_soloCar = carId;
    m_lagMeter.Clear(); // 聞く車が替わったら、ずれも測り直す（前の車の数字を平均に混ぜない）
}

RemoteCarSounds::Volumes RemoteCarSounds::GetVolumes(uint8_t carId, SyncMode mode) const
{
    const auto it = m_voices.find(carId);
    if (it == m_voices.end()) return {};
    const VolumeTrack& track = it->second.tracks[static_cast<size_t>(mode)];
    return { track.accel, track.curve };
}

void RemoteCarSounds::Clear()
{
    for (auto& [id, voice] : m_voices) Destroy(voice);
    m_voices.clear();
    m_lagMeter.Clear();
}

void RemoteCarSounds::Destroy(CarVoice& voice)
{
    m_sound.DestroyEmitter(voice.accel);
    m_sound.DestroyEmitter(voice.curve);
    voice.accel = 0;
    voice.curve = 0;
}

void RemoteCarSounds::DrawLagStats() const
{
    ImGui::TextUnformatted("音のずれ（本当の音から。直近10秒・bot だけ）");
    if (!m_hasTruth)
    {
        ImGui::TextDisabled("  bot がいないと測れない");
        return;
    }

    const auto drawLine = [this](const char* name, SoundLagMeter::Track track)
    {
        const SoundLagMeter::Stats stats = GetLagStats(track);
        if (stats.count == 0)
        {
            ImGui::Text("  %s: まだ測れていない", name);
            return;
        }
        ImGui::Text("  %s: 平均 %+4.0f ms  最大 %+4d ms  最後 %+4d ms  (%d回)",
            name, stats.averageMs, stats.maxMs, stats.lastMs, stats.count);
    };
    drawLine("同期あり", SoundLagMeter::Track::Synced);
    drawLine("同期なし", SoundLagMeter::Track::Raw);
}

void RemoteCarSounds::DrawDebugGUI()
{
    ImGui::SeparatorText("他車の音");
    ImGui::Checkbox("他車の音を鳴らす", &m_isEnabled);

    int mode = static_cast<int>(m_syncMode);
    ImGui::RadioButton("同期あり（画面の車と同じ時刻）", &mode, static_cast<int>(SyncMode::Synced));
    ImGui::RadioButton("同期なし（届いたまま）", &mode, static_cast<int>(SyncMode::Raw));
    ImGui::RadioButton("本当の音（bot の本当の操作。遅れ 0 の正解）", &mode, static_cast<int>(SyncMode::Truth));
    m_syncMode = static_cast<SyncMode>(mode);
    ImGui::TextDisabled("F4 でも切り替えられる。同期なしの音は、ゴーストの位置から聞こえる");

    DrawLagStats();

    bool isBgmEnabled = m_sound.IsBgmEnabled();
    if (ImGui::Checkbox("BGM（F5）", &isBgmEnabled)) m_sound.SetBgmEnabled(isBgmEnabled);
}
