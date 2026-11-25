#include "Game/Car/CarSoundComponent.h"
#include "Game/Car/CarController.h"
#include "Engine/Audio/ISoundPlayer.h"
#include "Engine/Core/TimeManager.h"

#include <algorithm>
#include <cmath>

namespace
{
    // アクセル音
    constexpr float ACCEL_PRESSED = 0.1f;          // これより前へ踏み込んだら鳴らす
    constexpr float ACCEL_FADE_IN_PER_SEC = 3.0f;  // 踏んだらすぐ鳴る
    constexpr float ACCEL_FADE_OUT_PER_SEC = 2.0f; // 離したら少し余韻を残して消える
    constexpr float ACCEL_MAX_VOLUME = 0.6f;       // 全体で大きすぎないように抑える

    // ドリフト音（サイドブレーキを引いて曲がっている間）
    constexpr float DRIFT_MIN_SPEED = 5.0f;         // これより遅いと鳴らさない
    constexpr float DRIFT_MIN_TURN = 0.05f;         // ハンドルをこれより切っていたら曲がっているとみなす
    constexpr float CURVE_FADE_IN_PER_SEC = 10.0f;
    constexpr float CURVE_FADE_OUT_PER_SEC = 6.0f;
    constexpr float CURVE_MAX_VOLUME = 1.0f;

    // 操作できない間（カウントダウン中・ゴール後）は両方とも消していく
    constexpr float STOP_FADE_PER_SEC = 5.0f;
}

CarSoundComponent::CarSoundComponent(const CarController* car, ISoundPlayer& sound)
    : m_car(car)
    , m_sound(sound)
{
}

void CarSoundComponent::Update()
{
    if (!m_car) return;

    const float dt = TimeManager::Instance().GetDeltaTime();

    // 最初の1回だけ、音量ゼロで鳴らし始める
    if (!m_isStarted)
    {
        m_sound.Play(SOUND_LABEL::AcceleratorSE);
        m_sound.Play(SOUND_LABEL::CurveSE);
        m_sound.SetVolume(SOUND_LABEL::AcceleratorSE, 0.0f);
        m_sound.SetVolume(SOUND_LABEL::CurveSE, 0.0f);
        m_isStarted = true;
    }

    // プレイヤーが操作できる間だけ鳴らす
    if (m_car->IsControlEnabled() && !m_car->IsFinished())
    {
        const CarInputState& input = m_car->GetCurrentInput();

        const bool isAccelPressed = (input.accel > ACCEL_PRESSED);
        m_accelVolume += dt * (isAccelPressed ? ACCEL_FADE_IN_PER_SEC : -ACCEL_FADE_OUT_PER_SEC);

        const bool isDrifting = std::abs(m_car->GetForwardSpeed()) > DRIFT_MIN_SPEED
            && std::abs(input.turn) > DRIFT_MIN_TURN
            && input.handbrake;
        m_curveVolume += dt * (isDrifting ? CURVE_FADE_IN_PER_SEC : -CURVE_FADE_OUT_PER_SEC);
    }
    else
    {
        m_accelVolume -= dt * STOP_FADE_PER_SEC;
        m_curveVolume -= dt * STOP_FADE_PER_SEC;
    }

    m_accelVolume = std::clamp(m_accelVolume, 0.0f, 1.0f);
    m_curveVolume = std::clamp(m_curveVolume, 0.0f, 1.0f);

    m_sound.SetVolume(SOUND_LABEL::AcceleratorSE, m_accelVolume * ACCEL_MAX_VOLUME);
    m_sound.SetVolume(SOUND_LABEL::CurveSE, m_curveVolume * CURVE_MAX_VOLUME);
}