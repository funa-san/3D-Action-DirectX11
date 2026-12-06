/**
 * @file CarSoundComponent.h
 * @brief 自車の走行音（アクセル音・ドリフト音）を鳴らす部品
 * @details 車の状態を読むだけで、物理には触らない。音量は物理（60Hz）ではなく、毎フレームの Update で変える
 */
#pragma once
#include "Engine/Object/Component.h"

class CarController;
class ISoundPlayer;

class CarSoundComponent : public Component
{
public:
    /**
     * @brief 音の元になる車と、鳴らす窓口を受け取る
     * @param car 同じ GameObject に付いている、自車を動かす部品（読むだけ）
     * @param sound 音を鳴らす窓口（車より長く生きるもの）
     */
    CarSoundComponent(const CarController* car, ISoundPlayer& sound);

    /// @brief 操作と速さに合わせて、音量を少しずつ変える
    void Update(float dt) override;

private:
    const CarController* m_car = nullptr; ///< 音の元になる車（持ち主は同じ GameObject）
    ISoundPlayer& m_sound;                ///< 音を鳴らす窓口
    float m_accelVolume = 0.0f;           ///< アクセル音の音量（0〜1）
    float m_curveVolume = 0.0f;           ///< ドリフト音の音量（0〜1）
    bool m_isStarted = false;             ///< 音を鳴らし始めたか（最初の1回だけ再生し、あとは音量だけ変える）
};