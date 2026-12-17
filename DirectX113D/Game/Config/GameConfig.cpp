#include "Game/Config/GameConfig.h"
#include "Engine/Utility/JsonRead.h"

#include <nlohmann/json.hpp>
#include <fstream>
#include <iomanip>
#include <iostream>

using json = nlohmann::json;

namespace
{
    /**
     * @brief {"pos":[x,y,z], "rot":[x,y,z], "scale":n} を読む
     * @details 読めない項目は元の値のまま残す
     */
    void ReadTransform(const json& node, TransformData& out)
    {
        DirectX::XMFLOAT3 pos = { out.posX, out.posY, out.posZ };
        JsonRead::Float3(JsonRead::Child(node, "pos"), pos);
        out.posX = pos.x;
        out.posY = pos.y;
        out.posZ = pos.z;

        DirectX::XMFLOAT3 rot = { out.rotX, out.rotY, out.rotZ };
        JsonRead::Float3(JsonRead::Child(node, "rot"), rot);
        out.rotX = rot.x;
        out.rotY = rot.y;
        out.rotZ = rot.z;

        JsonRead::Float(JsonRead::Child(node, "scale"), out.scale);
    }
}

void GameConfig::SaveTransformConfig(const std::string& savePath, const Camera* camera, const TransformData& allOffset, const std::map<std::string, TransformData>& objectTransforms)
{
    if (!camera) return;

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

    // 車全体の位置と向きは、ファイルにある値のまま残す（大きさだけ書く）
    // レース中の allOffset は物理が動かす今の姿勢なので、そのまま書くと「最後にいた場所と向き」が残り、
    // タイトルの展示の車（この向きを使う）が別の向きになって、登場の演出が手前から来てしまう
    TransformData stored = allOffset;
    {
        json old;
        if (JsonRead::LoadFile(savePath, old) && old.is_object())
        {
            ReadTransform(JsonRead::Child(old, "all_offset"), stored);
        }
    }
    j["all_offset"] = {
        {"pos", {stored.posX, stored.posY, stored.posZ}},
        {"rot", {stored.rotX, stored.rotY, stored.rotZ}},
        {"scale", allOffset.scale}
    };

    std::ofstream file(savePath);
    if (!file.is_open())
    {
        std::cout << "[Config Error] Failed to write " << savePath << std::endl;
        return;
    }
    file << std::setw(4) << j << std::endl;
}

bool GameConfig::LoadTransformConfig(const std::string& savePath, DirectX::XMFLOAT3& outCamEye, DirectX::XMFLOAT3& outCamTarget, float& outCamDist, float& outCamHeight, TransformData& outAllOffset, std::map<std::string, TransformData>& outObjTransforms)
{
    json j;
    if (!JsonRead::LoadFile(savePath, j) || !j.is_object()) return false;

    // 形の違う項目は読み飛ばして、既定値のまま残す（手で書き換えたファイルでも落ちない）
    const json& camera = JsonRead::Child(j, "camera");
    JsonRead::Float3(JsonRead::Child(camera, "eye"), outCamEye);
    JsonRead::Float3(JsonRead::Child(camera, "target"), outCamTarget);
    JsonRead::Float(JsonRead::Child(camera, "distance"), outCamDist);
    JsonRead::Float(JsonRead::Child(camera, "height"), outCamHeight);

    ReadTransform(JsonRead::Child(j, "all_offset"), outAllOffset);

    // それ以外の項目は、名前ごとの車の部品の姿勢
    for (auto& [name, node] : j.items())
    {
        if (name == "camera" || name == "all_offset" || !node.is_object()) continue;
        ReadTransform(node, outObjTransforms[name]);
    }
    return true;
}

bool GameConfig::LoadTitleConfig(const std::string& savePath, DirectX::XMFLOAT3& outCamEye, DirectX::XMFLOAT3& outCamTarget)
{
    json j;
    if (!JsonRead::LoadFile(savePath, j)) return false;

    const json& camera = JsonRead::Child(j, "camera");
    const bool hasEye = JsonRead::Float3(JsonRead::Child(camera, "eye"), outCamEye);
    const bool hasTarget = JsonRead::Float3(JsonRead::Child(camera, "target"), outCamTarget);
    return hasEye && hasTarget;
}