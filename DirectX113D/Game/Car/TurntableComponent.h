/**
 * @file TurntableComponent.h
 * @brief 展示の車をその場で回す「動かす部品」
 * @details 物理も入力も持たない。決まった場所で、向きだけを少しずつ回す。
 * タイトルの演出のために、置き場所からのずれ（位置・傾き）とタイヤの回り方を外から重ねられる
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

    /// @brief 回る速さを、すぐに変える
    void SetSpinSpeed(float degPerSec) { m_spinSpeed = degPerSec; m_targetSpinSpeed = degPerSec; }
    float GetSpinSpeed() const { return m_spinSpeed; }

    /// @brief 置き場所の向きから回した角度（度）
    float GetAngleDeg() const { return m_angleDeg; }

    /**
     * @brief 回る速さを、少しずつ目標へ近づける（急に止まったり回り出したりしない）
     * @param degPerSec 目標の速さ（度/秒）
     * @param response 近づく速さ（1/秒。大きいほど早く目標に着く）
     */
    void SetTargetSpinSpeed(float degPerSec, float response)
    {
        m_targetSpinSpeed = degPerSec;
        m_spinResponse = response;
    }

    /**
     * @brief 置き場所からのずれを重ねる（タイトルの演出用）
     * @param offset pose の位置と傾きは置き場所に足す（大きさは使わない）。速度とハンドルはそのまま見た目の部品へ渡す
     */
    void SetOffset(const CarMotionState& offset) { m_offset = offset; }

    /// @brief ずれを消して、ただ回るだけに戻す
    void ClearOffset() { m_offset = CarMotionState{}; }

    /// @brief 回る角度を進める
    void Update(float dt) override;

    /// @brief 今の姿勢（置き場所＋回した角度＋ずれ）
    CarMotionState GetMotionState() const override;

private:
    TransformData m_placement;                    ///< 置く場所・向き・大きさ
    float m_angleDeg = 0.0f;                      ///< 回した角度（度）
    float m_spinSpeed = DEFAULT_SPIN_SPEED;       ///< 1秒あたりに回す角度（度）
    float m_targetSpinSpeed = DEFAULT_SPIN_SPEED; ///< 近づけていく先の速さ（度/秒）
    float m_spinResponse = 0.0f;                  ///< 目標へ近づく速さ（1/秒）
    CarMotionState m_offset;                      ///< 置き場所に重ねるずれ（演出用）
};
