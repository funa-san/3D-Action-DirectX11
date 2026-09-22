#pragma once
#include "TransformData.h"
#include "ICarInput.h"
#include <DirectXMath.h>
#include <string>

/**
 * @class CarPhysics
 * @brief 車両の物理挙動（加速、摩擦、横滑り）を専門に計算するコンポーネント
 */
class CarPhysics
{
public:
    // この横滑り速度を超えたらドリフト状態とみなす
    static constexpr float SLIDE_THRESHOLD = 5.0f;
private:
    float m_carAcceleration = 0.5f;
    float m_carMaxSpeed = 50.0f;
    float m_turnSpeed = 1.5f;

    float m_normalFriction = 0.95f;
    float m_driftFriction = 0.98f;
    float m_handbrakeFriction = 0.90f;
    float m_driftOversteer = 1.2f;

    float m_velocityX = 0.0f;
    float m_velocityZ = 0.0f;
    float m_forwardSpeed = 0.0f;

    // 横滑りの速度。エフェクトの発生判定に使うため保持する
    float m_lateralSpeed = 0.0f;
public:
    void Init();
    void LoadConfig(const std::string& filePath);
    void SaveConfig(const std::string& filePath);

    /**
     * @brief 入力と地形情報を元に速度ベクトルを計算し、座標を更新する
     * @param dt デルタタイム
     * @param inputState プレイヤーまたはAIからの入力情報
     * @param allOffset 更新対象となるトランスフォームデータ
     * @param isOnRoad ダート(道外)判定フラグ
     */
    void Update(float dt, const CarInputState& inputState, TransformData* allOffset, bool isOnRoad);

    float GetVelocityX() const { return m_velocityX; }
    float GetVelocityZ() const { return m_velocityZ; }
    float GetForwardSpeed() const { return m_forwardSpeed; }

    /**
     * @brief 横滑りの速度を取得する（符号は滑っている向き）
     */
    float GetLateralSpeed() const { return m_lateralSpeed; }

    /**
     * @brief タイヤが滑っている（ドリフト中）かどうか
     */
    bool IsDrifting() const { return std::abs(m_lateralSpeed) > SLIDE_THRESHOLD; }

    void AddKnockback(float kx, float kz) { m_velocityX += kx; m_velocityZ += kz; }

    float* GetAccelPtr() { return &m_carAcceleration; }
    float* GetMaxSpeedPtr() { return &m_carMaxSpeed; }
    float* GetTurnSpeedPtr() { return &m_turnSpeed; }
    float* GetNormalFricPtr() { return &m_normalFriction; }
    float* GetDriftFricPtr() { return &m_driftFriction; }
    float* GetHandbrakeFricPtr() { return &m_handbrakeFriction; }
    float* GetDriftOversteerPtr() { return &m_driftOversteer; }
};