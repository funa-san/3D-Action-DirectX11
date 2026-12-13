#include "Game/RemoteCar/RemoteCarSounds.h"
#include "Game/Car/CarSoundMix.h"

#include <algorithm>
#include <cmath>
#include <imgui.h>

void RemoteCarSounds::Update(const RemoteCarManager::CarMap& cars, const Listener& listener, float dt)
{
    using namespace CarSoundMix;

    // いなくなった車（退出した人）の音を消す
    for (auto it = m_voices.begin(); it != m_voices.end();)
    {
        if (cars.find(it->first) == cars.end())
        {
            Destroy(it->second);
            it = m_voices.erase(it);
        }
        else
        {
            ++it;
        }
    }

    const bool isSynced = (m_syncMode == SyncMode::Synced);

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

        // どの時刻の車の音にするか
        // 同期あり：画面に描いている位置と速さ（先読みして、自車と同じ時刻に合わせてある）
        // 同期なし：届いたままの位置と速さ（遅れの分だけ後ろ）
        float posX = drive.GetPosX();
        float posZ = drive.GetPosZ();
        float forwardSpeed = drive.GetForwardSpeed();
        if (!isSynced)
        {
            const RemoteMotion& received = drive.GetReceivedMotion();
            posX = received.posX;
            posZ = received.posZ;
            forwardSpeed = ForwardSpeed(received.velX / RemotePrediction::FRAMES_PER_SEC,
                received.velZ / RemotePrediction::FRAMES_PER_SEC, received.yawDeg);
        }

        // 走っている間だけ、自車と同じ条件で鳴らす。ゴールした車・通信が途絶えた車は消していく
        const bool isDriving = m_isEnabled && !drive.IsFinished() && !drive.IsTimeout();
        if (isDriving)
        {
            const CarInputState& input = drive.GetLatestInput();
            const bool isAccelInput = IsAccelPressed(input);
            const bool isDriftInput = input.handbrake && std::abs(input.turn) > DRIFT_MIN_TURN;

            // 同期あり：操作が変わったのが届いたら、届くまでに遅れた分だけ音を先に進める
            // （相手はその分だけ前から踏んでいた。画面の車も、遅れの分だけ先へ進めて描いている）
            const float lateSec = isSynced && voice.hasInput
                ? (std::min)(static_cast<float>(drive.GetLastPacketAgeMs()) / 1000.0f, MAX_CATCH_UP_SEC) : 0.0f;
            const float accelDt = dt + ((isAccelInput != voice.wasAccelInput) ? lateSec : 0.0f);
            const float curveDt = dt + ((isDriftInput != voice.wasDriftInput) ? lateSec : 0.0f);
            voice.hasInput = true;
            voice.wasAccelInput = isAccelInput;
            voice.wasDriftInput = isDriftInput;

            voice.accelVolume = Fade(voice.accelVolume, isAccelInput, ACCEL_FADE_IN_PER_SEC, ACCEL_FADE_OUT_PER_SEC, accelDt);
            voice.curveVolume = Fade(voice.curveVolume, IsDrifting(forwardSpeed, input), CURVE_FADE_IN_PER_SEC, CURVE_FADE_OUT_PER_SEC, curveDt);
        }
        else
        {
            voice.hasInput = false;
            voice.accelVolume = Fade(voice.accelVolume, false, 0.0f, STOP_FADE_PER_SEC, dt);
            voice.curveVolume = Fade(voice.curveVolume, false, 0.0f, STOP_FADE_PER_SEC, dt);
        }

        // 自車からの距離と左右
        const Spatial spatial = ComputeSpatial(listener.posX, listener.posZ, listener.yawDeg, posX, posZ);
        const float gain = spatial.volume * REMOTE_GAIN;
        m_sound.SetEmitter(voice.accel, voice.accelVolume * ACCEL_MAX_VOLUME * gain, spatial.pan);
        m_sound.SetEmitter(voice.curve, voice.curveVolume * CURVE_MAX_VOLUME * gain, spatial.pan);
    }
}

void RemoteCarSounds::Clear()
{
    for (auto& [id, voice] : m_voices) Destroy(voice);
    m_voices.clear();
}

void RemoteCarSounds::Destroy(CarVoice& voice)
{
    m_sound.DestroyEmitter(voice.accel);
    m_sound.DestroyEmitter(voice.curve);
    voice.accel = 0;
    voice.curve = 0;
}

void RemoteCarSounds::DrawDebugGUI()
{
    ImGui::SeparatorText("他車の音");
    ImGui::Checkbox("他車の音を鳴らす", &m_isEnabled);

    int mode = static_cast<int>(m_syncMode);
    ImGui::RadioButton("同期あり（画面の車と同じ時刻）", &mode, static_cast<int>(SyncMode::Synced));
    ImGui::RadioButton("同期なし（届いたまま）", &mode, static_cast<int>(SyncMode::Raw));
    m_syncMode = static_cast<SyncMode>(mode);
    ImGui::TextDisabled("F4 でも切り替えられる。同期なしの音は、ゴーストの位置から聞こえる");

    bool isBgmEnabled = m_sound.IsBgmEnabled();
    if (ImGui::Checkbox("BGM（F5）", &isBgmEnabled)) m_sound.SetBgmEnabled(isBgmEnabled);
}
