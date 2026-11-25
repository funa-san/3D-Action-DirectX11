#include "Engine/Graphics/Camera/CameraTuning.h"
#include "Engine/Utility/JsonRead.h"

#include <nlohmann/json.hpp>
#include <fstream>
#include <iomanip>
#include <iostream>

using json = nlohmann::json;

bool CameraTuningFile::Load(const std::string& path, CameraTuning& outTuning, float& outDistance, float& outHeight)
{
    json j;
    if (!JsonRead::LoadFile(path, j) || !j.is_object()) return false;

    const json& normal = JsonRead::Child(j, "normal");
    JsonRead::Float(JsonRead::Child(normal, "distance"), outDistance);
    JsonRead::Float(JsonRead::Child(normal, "height"), outHeight);
    JsonRead::Float(JsonRead::Child(normal, "fov_deg"), outTuning.fovDeg);
    JsonRead::Float(JsonRead::Child(normal, "look_height_ratio"), outTuning.lookHeightRatio);
    JsonRead::Float(JsonRead::Child(normal, "yaw_smooth_time"), outTuning.yawSmoothTime);
    JsonRead::Float(JsonRead::Child(normal, "yaw_smooth_time_cinematic"), outTuning.yawSmoothTimeCinematic);
    JsonRead::Float(JsonRead::Child(normal, "fov_follow"), outTuning.fovFollow);

    const json& speed = JsonRead::Child(j, "speed");
    JsonRead::Float(JsonRead::Child(speed, "pullback_max"), outTuning.pullbackMax);
    JsonRead::Float(JsonRead::Child(speed, "pullback_start_ratio"), outTuning.pullbackStartRatio);
    JsonRead::Float(JsonRead::Child(speed, "pullback_full_speed"), outTuning.pullbackFullSpeed);
    JsonRead::Float(JsonRead::Child(speed, "distance_follow"), outTuning.distanceFollow);
    JsonRead::Float(JsonRead::Child(speed, "fov_add"), outTuning.speedFovAdd);

    const json& corner = JsonRead::Child(j, "corner");
    JsonRead::Float(JsonRead::Child(corner, "yaw_deg"), outTuning.cornerYawDeg);
    JsonRead::Float(JsonRead::Child(corner, "full_yaw_rate_deg"), outTuning.cornerFullYawRateDeg);
    JsonRead::Float(JsonRead::Child(corner, "smooth_time"), outTuning.cornerSmoothTime);

    const json& boost = JsonRead::Child(j, "boost");
    JsonRead::Float(JsonRead::Child(boost, "distance_add"), outTuning.boostDistanceAdd);
    JsonRead::Float(JsonRead::Child(boost, "height_add"), outTuning.boostHeightAdd);
    JsonRead::Float(JsonRead::Child(boost, "fov_add"), outTuning.boostFovAdd);
    JsonRead::Float(JsonRead::Child(boost, "follow_in"), outTuning.boostFollowIn);
    JsonRead::Float(JsonRead::Child(boost, "follow_out"), outTuning.boostFollowOut);
    return true;
}

bool CameraTuningFile::Save(const std::string& path, const CameraTuning& tuning, float distance, float height)
{
    json j;
    j["normal"] = {
        {"distance", distance},
        {"height", height},
        {"fov_deg", tuning.fovDeg},
        {"look_height_ratio", tuning.lookHeightRatio},
        {"yaw_smooth_time", tuning.yawSmoothTime},
        {"yaw_smooth_time_cinematic", tuning.yawSmoothTimeCinematic},
        {"fov_follow", tuning.fovFollow}
    };
    j["speed"] = {
        {"pullback_max", tuning.pullbackMax},
        {"pullback_start_ratio", tuning.pullbackStartRatio},
        {"pullback_full_speed", tuning.pullbackFullSpeed},
        {"distance_follow", tuning.distanceFollow},
        {"fov_add", tuning.speedFovAdd}
    };
    j["corner"] = {
        {"yaw_deg", tuning.cornerYawDeg},
        {"full_yaw_rate_deg", tuning.cornerFullYawRateDeg},
        {"smooth_time", tuning.cornerSmoothTime}
    };
    j["boost"] = {
        {"distance_add", tuning.boostDistanceAdd},
        {"height_add", tuning.boostHeightAdd},
        {"fov_add", tuning.boostFovAdd},
        {"follow_in", tuning.boostFollowIn},
        {"follow_out", tuning.boostFollowOut}
    };

    std::ofstream file(path);
    if (!file.is_open())
    {
        std::cout << "[Config Error] Failed to write " << path << std::endl;
        return false;
    }
    file << std::setw(4) << j << std::endl;
    return true;
}
