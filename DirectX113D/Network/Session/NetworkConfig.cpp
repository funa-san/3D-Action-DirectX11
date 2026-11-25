#include "Network/Session/NetworkConfig.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <nlohmann/json.hpp>

using json = nlohmann::json;

NetworkConfig NetworkConfig::LoadOrDefault(const std::string& path)
{
    NetworkConfig config;

    std::ifstream file(path);
    if (!file.is_open())
    {
        std::cout << "[Network] Config not found (" << path << "). Generating a default one." << std::endl;

        // 次回以降そのまま編集できるよう、既定値のファイルを書き出しておく
        config.Save(path);

        std::cout << "[Network] Using defaults: " << config.serverIp << ":" << config.serverPort << std::endl;
        return config;
    }

    try
    {
        json j;
        file >> j;

        if (j.contains("serverIp"))          config.serverIp = j["serverIp"].get<std::string>();
        if (j.contains("serverPort"))        config.serverPort = j["serverPort"].get<uint16_t>();
        if (j.contains("targetPlayerCount")) config.targetPlayerCount = j["targetPlayerCount"].get<int>();
    }
    catch (const std::exception& e)
    {
        // 設定が壊れていても起動できるよう、デフォルト値へ倒す
        std::cout << "[Network] Failed to parse config: " << e.what()
            << ". Using defaults." << std::endl;
        return NetworkConfig{};
    }

    // 設定ミスでスタートグリッドの割り当てが破綻しないよう、範囲内に収める
    config.targetPlayerCount = std::clamp(config.targetPlayerCount, 1, MAX_SUPPORTED_PLAYERS);

    std::cout << "[Network] Config loaded: " << config.serverIp << ":" << config.serverPort
        << " (players: " << config.targetPlayerCount << ")" << std::endl;

    return config;
}

bool NetworkConfig::Save(const std::string& path) const
{
    // 出力先のフォルダが存在しない場合に備えて作成しておく
    const std::filesystem::path filePath(path);
    if (filePath.has_parent_path())
    {
        std::error_code ec;
        std::filesystem::create_directories(filePath.parent_path(), ec);
    }

    std::ofstream file(path);
    if (!file.is_open())
    {
        std::cout << "[Network] Failed to write config: " << path << std::endl;
        return false;
    }

    json j;
    j["serverIp"] = serverIp;
    j["serverPort"] = serverPort;
    j["targetPlayerCount"] = targetPlayerCount;

    file << std::setw(4) << j << std::endl;
    return true;
}