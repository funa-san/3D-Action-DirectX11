#include "JsonRead.h"

#include <fstream>
#include <iostream>

const nlohmann::json& JsonRead::Empty()
{
    static const nlohmann::json EMPTY;
    return EMPTY;
}

bool JsonRead::LoadFile(const std::string& path, nlohmann::json& out)
{
    // ファイルが無いのは初回起動などで普通にあるので、ログを出すかは呼び出し側に任せる
    std::ifstream file(path);
    if (!file.is_open()) return false;

    try
    {
        file >> out;
        return true;
    }
    catch (const nlohmann::json::exception& e)
    {
        std::cout << "[Config Error] Failed to parse " << path << ": " << e.what() << std::endl;
        return false;
    }
}

const nlohmann::json& JsonRead::Child(const nlohmann::json& parent, const char* key)
{
    if (!parent.is_object()) return Empty();
    const auto it = parent.find(key);
    return (it != parent.end()) ? *it : Empty();
}

const nlohmann::json& JsonRead::Element(const nlohmann::json& array, size_t index)
{
    if (!array.is_array() || index >= array.size()) return Empty();
    return array[index];
}

bool JsonRead::Float(const nlohmann::json& value, float& out)
{
    if (!value.is_number()) return false;
    out = value.get<float>();
    return true;
}

bool JsonRead::Int(const nlohmann::json& value, int& out)
{
    if (!value.is_number_integer()) return false;
    out = value.get<int>();
    return true;
}

bool JsonRead::String(const nlohmann::json& value, std::string& out)
{
    if (!value.is_string()) return false;
    out = value.get<std::string>();
    return true;
}

bool JsonRead::Floats(const nlohmann::json& value, float* out, size_t count)
{
    if (!value.is_array() || value.size() < count) return false;

    for (size_t i = 0; i < count; ++i)
    {
        if (!value[i].is_number()) return false;
    }
    for (size_t i = 0; i < count; ++i)
    {
        out[i] = value[i].get<float>();
    }
    return true;
}

bool JsonRead::Float2(const nlohmann::json& value, DirectX::XMFLOAT2& out)
{
    float v[2];
    if (!Floats(value, v, 2)) return false;
    out = { v[0], v[1] };
    return true;
}

bool JsonRead::Float3(const nlohmann::json& value, DirectX::XMFLOAT3& out)
{
    float v[3];
    if (!Floats(value, v, 3)) return false;
    out = { v[0], v[1], v[2] };
    return true;
}
