#include "CarPhysics.h"
#include <cmath>
#include <fstream>
#include <iomanip>
#include <nlohmann/json.hpp>
using json = nlohmann::json;

namespace
{
    // 物理シミュレーション用の定数
    constexpr float AIR_RESISTANCE = 0.98f;
    constexpr float DIRT_SPEED_PENALTY = 0.94f;
    constexpr float DIRT_LATERAL_FRICTION = 0.995f;
    constexpr float MIN_TURN_SPEED = 0.5f;
    constexpr float VELOCITY_LIMIT_PENALTY = 0.95f;
}

void CarPhysics::Init()
{
    m_velocityX = 0.0f;
    m_velocityZ = 0.0f;
    m_forwardSpeed = 0.0f;
}

void CarPhysics::Update(float dt, const CarInputState& inputState, TransformData* allOffset, bool isOnRoad)
{
    if (!allOffset) return;

    // 60FPSを基準とした経過フレーム数
    const float frames = dt * 60.0f;

    // 現在の向いている方向に基づくローカル軸を算出
    float radY = DirectX::XMConvertToRadians(allOffset->rotY);
    float s, c;
    DirectX::XMScalarSinCos(&s, &c, radY);
    float forwardX = s, forwardZ = c;
    float rightX = c, rightZ = -s;

    // アクセル入力によるワールド速度の加算（加速量は経過時間に比例する）
    m_velocityX += forwardX * inputState.accel * m_carAcceleration * frames;
    m_velocityZ += forwardZ * inputState.accel * m_carAcceleration * frames;

    // 速度ベクトルを進行方向と側面方向に分解する
    m_forwardSpeed = (m_velocityX * forwardX) + (m_velocityZ * forwardZ);
    float lateralSpeed = (m_velocityX * rightX) + (m_velocityZ * rightZ);

    // エフェクト側から滑り具合を参照できるように記録しておく
    m_lateralSpeed = lateralSpeed;

    // 毎フレームx倍型の減衰は frames 乗にする。
    // こうするとフレームレートが変わっても、同じ時間で同じだけ減衰する
    m_forwardSpeed *= std::pow(AIR_RESISTANCE, frames);

    // 路面状況と入力に応じた横方向の摩擦係数の決定
    float lateralFriction = m_normalFriction;
    if (!isOnRoad)
    {
        m_forwardSpeed *= std::pow(DIRT_SPEED_PENALTY, frames); // ダート時は泥に足を取られて減速する
        lateralFriction = DIRT_LATERAL_FRICTION;                // 横方向には氷上のように滑る
    }
    if (inputState.handbrake)
    {
        lateralFriction = m_handbrakeFriction; // サイドブレーキによる強制的なスライド
    }
    else if (std::abs(lateralSpeed) > SLIDE_THRESHOLD)
    {
        lateralFriction = m_driftFriction; // 速度が閾値を超えたら滑り続ける（慣性ドリフト）
    }

    lateralSpeed *= std::pow(lateralFriction, frames);

    // ステアリング操作（一定の速度が出ていないと曲がれない仕様）
    // 旋回量も経過時間に比例させる
    if (std::abs(m_forwardSpeed) > MIN_TURN_SPEED)
    {
        float turnPower = (m_forwardSpeed > 0.0f) ? 1.0f : -1.0f; // 後退時は逆ハンドルになるよう補正
        float driftOversteer = (inputState.handbrake) ? m_driftOversteer : 1.0f;
        allOffset->rotY += inputState.turn * m_turnSpeed * turnPower * driftOversteer * frames;
    }

    // 個別に計算した速度ベクトルを再度ワールド空間(X, Z)のベクトルに合成する
    m_velocityX = (m_forwardSpeed * forwardX) + (lateralSpeed * rightX);
    m_velocityZ = (m_forwardSpeed * forwardZ) + (lateralSpeed * rightZ);

    // 最高速度の制限処理
    float currentSpeedSq = m_velocityX * m_velocityX + m_velocityZ * m_velocityZ;
    if (currentSpeedSq > m_carMaxSpeed * m_carMaxSpeed)
    {
        const float limitDecay = std::pow(VELOCITY_LIMIT_PENALTY, frames);
        m_velocityX *= limitDecay;
        m_velocityZ *= limitDecay;
    }

    // 最終的な計算結果をTransformに適用（移動距離は経過時間に比例する）
    allOffset->posX += m_velocityX * frames;
    allOffset->posZ += m_velocityZ * frames;
}

void CarPhysics::LoadConfig(const std::string& filePath)
{
    std::ifstream file(filePath);
    if (!file.is_open()) return;
    json j;
    try { file >> j; }
    catch (...) { return; }
    if (!j.is_object()) return;

    if (j.contains("acceleration"))       m_carAcceleration = j["acceleration"];
    if (j.contains("max_speed"))          m_carMaxSpeed = j["max_speed"];
    if (j.contains("turn_speed"))         m_turnSpeed = j["turn_speed"];
    if (j.contains("normal_friction"))    m_normalFriction = j["normal_friction"];
    if (j.contains("drift_friction"))     m_driftFriction = j["drift_friction"];
    if (j.contains("handbrake_friction")) m_handbrakeFriction = j["handbrake_friction"];
    if (j.contains("drift_oversteer"))    m_driftOversteer = j["drift_oversteer"];
}

void CarPhysics::SaveConfig(const std::string& filePath)
{
    json j;
    j["acceleration"] = m_carAcceleration;
    j["max_speed"] = m_carMaxSpeed;
    j["turn_speed"] = m_turnSpeed;
    j["normal_friction"] = m_normalFriction;
    j["drift_friction"] = m_driftFriction;
    j["handbrake_friction"] = m_handbrakeFriction;
    j["drift_oversteer"] = m_driftOversteer;

    std::ofstream file(filePath);
    if (file.is_open()) file << std::setw(4) << j << std::endl;
}