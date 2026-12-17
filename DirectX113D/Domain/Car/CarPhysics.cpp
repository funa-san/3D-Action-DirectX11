#include "Domain/Car/CarPhysics.h"

#include <cstring>
#include <fstream>
#include <iomanip>
#include <nlohmann/json.hpp>
using json = nlohmann::json;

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
    // サーバーも同じ式で公式の値のハッシュを作るので、本体は Shared にある
    return CarPhysicsCore::HashParams(params);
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

CarPhysicsState CarPhysics::Step(const CarPhysicsParams& params, const CarPhysicsState& state,
    const CarInputState& input, bool isOnRoad, float dt)
{
    return CarPhysicsCore::Step(params, state, input, isOnRoad, dt);
}
