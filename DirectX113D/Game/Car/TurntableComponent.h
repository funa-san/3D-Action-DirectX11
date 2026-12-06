/**
 * @file TurntableComponent.h
 * @brief 展示の車をその場で回す「動かす部品」
 * @details 物理も入力も持たない。決まった場所で、向きだけを少しずつ回す
 */
#pragma once
#include "Engine/Object/Component.h"
#include "Game/Car/CarMotion.h"

class TurntableComponent : public Component, public ICarMotionSource
{
public:
    static constexpr float DEFAULT_SPIN_SPEED = 18.0f; ///< 普段の回る速さ（度/秒）

    /**
     * @param placement 置く場所・向き・大きさ（向きはここから回し始める）
     */
    explicit TurntableComponent(const TransformData& placement) : m_placement(placement) {}

    /// @brief 回る速さを変える（画面を切り替える時の演出など）
    void SetSpinSpeed(float degPerSec) { m_spinSpeed = degPerSec; }
    float GetSpinSpeed() const { return m_spinSpeed; }

    /// @brief 回る角度を進める
    void Update(float dt) override;

    /// @brief 今の姿勢（止まっているので、速さとハンドルは 0）
    CarMotionState GetMotionState() const override;

private:
    TransformData m_placement;              ///< 置く場所・向き・大きさ
    float m_angleDeg = 0.0f;                ///< 回した角度（度）
    float m_spinSpeed = DEFAULT_SPIN_SPEED; ///< 1秒あたりに回す角度（度）
};