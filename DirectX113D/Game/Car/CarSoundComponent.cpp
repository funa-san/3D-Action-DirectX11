#include "Game/Car/CarSoundComponent.h"
#include "Game/Car/CarController.h"
#include "Game/Car/CarSoundMix.h"
#include "Engine/Audio/ISoundPlayer.h"

CarSoundComponent::CarSoundComponent(const CarController* car, ISoundPlayer& sound)
    : m_car(car)
    , m_sound(sound)
{
}

void CarSoundComponent::Update(float dt)
{
    using namespace CarSoundMix;
    if (!m_car) return;

    // 最初の1回だけ、音量ゼロで鳴らし始める
    if (!m_isStarted)
    {
        m_sound.Play(SOUND_LABEL::AcceleratorSE);
        m_sound.Play(SOUND_LABEL::CurveSE);
        m_sound.SetVolume(SOUND_LABEL::AcceleratorSE, 0.0f);
        m_sound.SetVolume(SOUND_LABEL::CurveSE, 0.0f);
        m_isStarted = true;
    }

    // プレイヤーが操作できる間だけ鳴らす（鳴らす条件は他車の音と同じ CarSoundMix で決める）
    if (m_car->IsControlEnabled() && !m_car->IsFinished())
    {
        const CarInputState& input = m_car->GetCurrentInput();
        m_accelVolume = Fade(m_accelVolume, IsAccelPressed(input), ACCEL_FADE_IN_PER_SEC, ACCEL_FADE_OUT_PER_SEC, dt);
        m_curveVolume = Fade(m_curveVolume, IsDrifting(m_car->GetForwardSpeed(), input), CURVE_FADE_IN_PER_SEC, CURVE_FADE_OUT_PER_SEC, dt);
    }
    else
    {
        m_accelVolume = Fade(m_accelVolume, false, 0.0f, STOP_FADE_PER_SEC, dt);
        m_curveVolume = Fade(m_curveVolume, false, 0.0f, STOP_FADE_PER_SEC, dt);
    }

    m_sound.SetVolume(SOUND_LABEL::AcceleratorSE, m_accelVolume * ACCEL_MAX_VOLUME);
    m_sound.SetVolume(SOUND_LABEL::CurveSE, m_curveVolume * CURVE_MAX_VOLUME);
}
