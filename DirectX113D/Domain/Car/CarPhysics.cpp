#include "Domain/Car/CarPhysics.h"
#include "ItemRules.h"

#include <cmath>
#include <cstring>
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
    m_lateralSpeed = 0.0f;
}

void CarPhysics::Update(float dt, const CarInputState& inputState, TransformData* allOffset, bool isOnRoad)
{
    if (!allOffset) return;

    // 姿勢は TransformData に、速度はこのクラスにあるので、1つの状態にまとめて計算する
    CarPhysicsState current;
    current.posX = allOffset->posX;
    current.posZ = allOffset->posZ;
    current.yawDeg = allOffset->rotY;
    current.velX = m_velocityX;
    current.velZ = m_velocityZ;

    const CarPhysicsState next = Step(m_params, current, inputState, isOnRoad, dt);

    // 結果を書き戻す
    allOffset->posX = next.posX;
    allOffset->posZ = next.posZ;
    allOffset->rotY = next.yawDeg;
    m_velocityX = next.velX;
    m_velocityZ = next.velZ;
    m_forwardSpeed = next.forwardSpeed;
    m_lateralSpeed = next.lateralSpeed;
}

CarPhysicsState CarPhysics::Step(const CarPhysicsParams& params, const CarPhysicsState& state,
    const CarInputState& input, bool isOnRoad, float dt)
{
    CarPhysicsState next = state;

    // 60FPSを基準とした経過フレーム数
    const float frames = dt * 60.0f;

    // 現在の向いている方向に基づくローカル軸を算出
    // 車のモデルは yaw の向き (sin, cos) に後ろを向けているので、車の前はその逆になる
    const float radY = DirectX::XMConvertToRadians(state.yawDeg);
    float s, c;
    DirectX::XMScalarSinCos(&s, &c, radY);
    const float forwardX = -s, forwardZ = -c; // 車の前
    const float rightX = -c, rightZ = s;      // 車の右

    // ダッシュ中はアクセル全開（+1 が前進）を BOOST_ACCEL_SCALE 倍にし、最高速も上げる
    // 倍率は ItemRules.h にあり、受け手のデッドレコニングも同じ式を回すので、他車のダッシュも同じように予想できる
    // スピン中はアクセルが効かない（スピンも ItemRules.h の値で回すので、受け手の先読みも同じ式で回る）
    const float accelInput = input.spin ? 0.0f : (input.boost ? BOOST_ACCEL_SCALE : input.accel);
    const float maxSpeed = input.boost ? params.maxSpeed * BOOST_MAX_SPEED_SCALE : params.maxSpeed;

    // アクセル入力によるワールド速度の加算（加速量は経過時間に比例する）
    next.velX += forwardX * accelInput * params.acceleration * frames;
    next.velZ += forwardZ * accelInput * params.acceleration * frames;

    // 速度ベクトルを進行方向と側面方向に分解する
    float forwardSpeed = (next.velX * forwardX) + (next.velZ * forwardZ);
    float lateralSpeed = (next.velX * rightX) + (next.velZ * rightZ);

    // エフェクト側から滑り具合を参照できるように記録しておく
    next.lateralSpeed = lateralSpeed;

    // 毎フレームx倍型の減衰は frames 乗にする。
    // こうするとフレームレートが変わっても、同じ時間で同じだけ減衰する
    forwardSpeed *= std::pow(AIR_RESISTANCE, frames);

    // 路面状況と入力に応じた横方向の摩擦係数の決定
    float lateralFriction = params.normalFriction;
    if (!isOnRoad)
    {
        forwardSpeed *= std::pow(DIRT_SPEED_PENALTY, frames); // ダート時は泥に足を取られて減速する
        lateralFriction = DIRT_LATERAL_FRICTION;              // 横方向には氷上のように滑る
    }
    if (input.handbrake)
    {
        lateralFriction = params.handbrakeFriction; // サイドブレーキによる強制的なスライド
        forwardSpeed *= std::pow(params.handbrakeDrag, frames); // 後輪が止まる分、前への速さも落ちる
    }
    else if (std::abs(lateralSpeed) > SLIDE_THRESHOLD)
    {
        lateralFriction = params.driftFriction; // 速度が閾値を超えたら滑り続ける（慣性ドリフト）
    }

    lateralSpeed *= std::pow(lateralFriction, frames);

    if (input.spin)
    {
        // オイルでスピン：ハンドルは効かず、車がくるくる回りながら、前にも横にも速さを失う
        forwardSpeed *= std::pow(OIL_SPIN_SPEED_KEEP, frames);
        lateralSpeed *= std::pow(OIL_SPIN_SPEED_KEEP, frames);
        next.yawDeg += OIL_SPIN_DEG_PER_SEC * dt;
    }
    // ステアリング操作（一定の速度が出ていないと曲がれない仕様）
    // 旋回量も経過時間に比例させる
    else if (std::abs(forwardSpeed) > MIN_TURN_SPEED)
    {
        // turn は +1 が左。前進中は yaw を減らすと左へ曲がるので -1、後退時は逆ハンドルになるよう +1
        const float turnPower = (forwardSpeed > 0.0f) ? -1.0f : 1.0f;
        const float driftOversteer = (input.handbrake) ? params.driftOversteer : 1.0f;
        next.yawDeg += input.turn * params.turnSpeed * turnPower * driftOversteer * frames;
    }

    // 個別に計算した速度ベクトルを再度ワールド空間(X, Z)のベクトルに合成する
    next.velX = (forwardSpeed * forwardX) + (lateralSpeed * rightX);
    next.velZ = (forwardSpeed * forwardZ) + (lateralSpeed * rightZ);

    // 最高速度の制限処理
    const float currentSpeedSq = next.velX * next.velX + next.velZ * next.velZ;
    if (currentSpeedSq > maxSpeed * maxSpeed)
    {
        const float limitDecay = std::pow(VELOCITY_LIMIT_PENALTY, frames);
        next.velX *= limitDecay;
        next.velZ *= limitDecay;
    }

    // 移動距離は経過時間に比例する
    next.posX += next.velX * frames;
    next.posZ += next.velZ * frames;
    next.forwardSpeed = forwardSpeed;
    return next;
}

bool CarPhysics::LoadParams(const std::string& filePath, CarPhysicsParams& params)
{
    std::ifstream file(filePath);
    if (!file.is_open()) return false;
    json j;
    try { file >> j; }
    catch (...) { return false; }
    if (!j.is_object()) return false;

    // 数値で書かれている項目だけ読む（型が違っても例外で止まらないように）
    const auto read = [&j](const char* key, float& value)
        {
            const auto it = j.find(key);
            if (it != j.end() && it->is_number()) value = it->get<float>();
        };

    read("acceleration", params.acceleration);
    read("max_speed", params.maxSpeed);
    read("turn_speed", params.turnSpeed);
    read("normal_friction", params.normalFriction);
    read("drift_friction", params.driftFriction);
    read("handbrake_friction", params.handbrakeFriction);
    read("drift_oversteer", params.driftOversteer);
    read("handbrake_drag", params.handbrakeDrag);
    return true;
}

uint32_t CarPhysics::HashParams(const CarPhysicsParams& params)
{
    // 1バイトずつ混ぜて掛けるだけの軽いハッシュ。暗号用ではなく、設定の食い違いを見つけるためのもの
    constexpr uint32_t FNV_OFFSET_BASIS = 2166136261u;
    constexpr uint32_t FNV_PRIME = 16777619u;

    uint32_t hash = FNV_OFFSET_BASIS;

    // 構造体を丸ごと読むとパディングまで混ざりうるので、値を1つずつ決まった順に足す
    const auto add = [&hash](float value)
        {
            uint32_t bits = 0;
            std::memcpy(&bits, &value, sizeof(bits));
            for (int i = 0; i < 4; ++i)
            {
                hash ^= (bits >> (i * 8)) & 0xFFu;
                hash *= FNV_PRIME;
            }
        };

    add(params.acceleration);
    add(params.maxSpeed);
    add(params.turnSpeed);
    add(params.normalFriction);
    add(params.driftFriction);
    add(params.handbrakeFriction);
    add(params.driftOversteer);
    add(params.handbrakeDrag);
    return hash;
}

void CarPhysics::SaveConfig(const std::string& filePath) const
{
    json j;
    j["acceleration"] = m_params.acceleration;
    j["max_speed"] = m_params.maxSpeed;
    j["turn_speed"] = m_params.turnSpeed;
    j["normal_friction"] = m_params.normalFriction;
    j["drift_friction"] = m_params.driftFriction;
    j["handbrake_friction"] = m_params.handbrakeFriction;
    j["drift_oversteer"] = m_params.driftOversteer;
    j["handbrake_drag"] = m_params.handbrakeDrag;

    std::ofstream file(filePath);
    if (file.is_open()) file << std::setw(4) << j << std::endl;
}