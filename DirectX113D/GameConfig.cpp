#include "GameConfig.h"
#include <nlohmann/json.hpp>
#include <fstream>
#include <iomanip>

using json = nlohmann::json;

void GameConfig::SaveTransformConfig(const std::string& savePath, const std::shared_ptr<CameraComponent>& camera, const TransformData& allOffset, const std::map<std::string, TransformData>& objectTransforms)
{
    json j;

    j["camera"] = {
        {"eye", { camera->GetEye().x, camera->GetEye().y, camera->GetEye().z }},
        {"target", { camera->GetTarget().x, camera->GetTarget().y, camera->GetTarget().z }},
        {"distance", camera->GetDistance()},
        {"height", camera->GetHeight()}
    };

    for (auto& [name, data] : objectTransforms)
    {
        j[name] = {
            {"pos", {data.posX, data.posY, data.posZ}},
            {"rot", {data.rotX, data.rotY, data.rotZ}},
            {"scale", data.scale}
        };
    }

    j["all_offset"] = {
        {"pos", {allOffset.posX, allOffset.posY, allOffset.posZ}},
        {"rot", {allOffset.rotX, allOffset.rotY, allOffset.rotZ}},
        {"scale", allOffset.scale}
    };

    std::ofstream file(savePath);
    if (file.is_open()) file << std::setw(4) << j << std::endl;
}

bool GameConfig::LoadTransformConfig(const std::string& savePath, DirectX::XMFLOAT3& outCamEye, DirectX::XMFLOAT3& outCamTarget, float& outCamDist, float& outCamHeight, TransformData& outAllOffset, std::map<std::string, TransformData>& outObjTransforms)
{
    std::ifstream file(savePath);
    if (!file.is_open()) return false;

    json j;
    try { file >> j; }
    catch (...) { return false; }

    if (!j.is_object()) return false;

    if (j.contains("camera"))
    {
        auto& c = j["camera"];
        outCamEye = { c["eye"][0].get<float>(), c["eye"][1].get<float>(), c["eye"][2].get<float>() };
        outCamTarget = { c["target"][0].get<float>(), c["target"][1].get<float>(), c["target"][2].get<float>() };
        if (c.contains("distance")) outCamDist = c["distance"].get<float>();
        if (c.contains("height"))   outCamHeight = c["height"].get<float>();
    }

    if (j.contains("all_offset")) {
        auto& a = j["all_offset"];
        outAllOffset.posX = a["pos"][0]; outAllOffset.posY = a["pos"][1]; outAllOffset.posZ = a["pos"][2];
        outAllOffset.rotX = a["rot"][0]; outAllOffset.rotY = a["rot"][1]; outAllOffset.rotZ = a["rot"][2];
        outAllOffset.scale = a["scale"];
    }

    for (auto& [name, data] : j.items()) {
        if (name == "camera" || name == "all_offset") continue;
        outObjTransforms[name].posX = data["pos"][0]; outObjTransforms[name].posY = data["pos"][1]; outObjTransforms[name].posZ = data["pos"][2];
        outObjTransforms[name].rotX = data["rot"][0]; outObjTransforms[name].rotY = data["rot"][1]; outObjTransforms[name].rotZ = data["rot"][2];
        outObjTransforms[name].scale = data["scale"];
    }
    return true;
}

bool GameConfig::LoadTitleConfig(const std::string& savePath, DirectX::XMFLOAT3& outCamEye, DirectX::XMFLOAT3& outCamTarget)
{
    std::ifstream file(savePath);
    if (!file.is_open()) return false;

    json j;
    try { file >> j; }
    catch (...) { return false; }

    if (j.contains("camera")) {
        auto& c = j["camera"];
        outCamEye = { c["eye"][0].get<float>(), c["eye"][1].get<float>(), c["eye"][2].get<float>() };
        outCamTarget = { c["target"][0].get<float>(), c["target"][1].get<float>(), c["target"][2].get<float>() };
        return true;
    }
    return false;
}