#include "GraphicsConfig.h"
#include "LightingManager.h"
#include "PostProcess.h"

#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <nlohmann/json.hpp>

using json = nlohmann::json;

void GraphicsConfig::Load(const std::string& path)
{
    std::ifstream file(path);
    if (!file.is_open())
    {
        std::cout << "[Graphics] Config not found (" << path << "). Using defaults." << std::endl;
        return;
    }

    try
    {
        json j;
        file >> j;

        if (j.contains("lighting"))
        {
            const auto& l = j["lighting"];
            auto& s = LightingManager::Instance().GetSettings();

            if (l.contains("timeOfDay"))         s.timeOfDay = l["timeOfDay"].get<float>();
            if (l.contains("sunIntensityScale")) s.sunIntensityScale = l["sunIntensityScale"].get<float>();
            if (l.contains("ambientScale"))      s.ambientScale = l["ambientScale"].get<float>();
            if (l.contains("specularStrength"))  s.specularStrength = l["specularStrength"].get<float>();
        }

        PostProcess* pp = PostProcessAccess::Get();
        if (pp && j.contains("postProcess"))
        {
            const auto& p = j["postProcess"];
            auto& s = pp->GetSettings();

            if (p.contains("enabled"))             s.enabled = p["enabled"].get<bool>();
            if (p.contains("bloomThreshold"))      s.bloomThreshold = p["bloomThreshold"].get<float>();
            if (p.contains("bloomKnee"))           s.bloomKnee = p["bloomKnee"].get<float>();
            if (p.contains("bloomIntensity"))      s.bloomIntensity = p["bloomIntensity"].get<float>();
            if (p.contains("bloomStretch"))        s.bloomStretch = p["bloomStretch"].get<float>();
            if (p.contains("exposure"))            s.exposure = p["exposure"].get<float>();
            if (p.contains("saturation"))          s.saturation = p["saturation"].get<float>();
            if (p.contains("contrast"))            s.contrast = p["contrast"].get<float>();
            if (p.contains("speedBlurScale"))      s.speedBlurScale = p["speedBlurScale"].get<float>();
            if (p.contains("blurInnerRadius"))     s.blurInnerRadius = p["blurInnerRadius"].get<float>();
            if (p.contains("chromaticAberration")) s.chromaticAberration = p["chromaticAberration"].get<float>();
        }

        std::cout << "[Graphics] Config loaded: " << path << std::endl;
    }
    catch (const std::exception& e)
    {
        // 壊れていても既定値で起動できるようにする
        std::cout << "[Graphics] Failed to parse config: " << e.what() << std::endl;
    }
}

bool GraphicsConfig::Save(const std::string& path)
{
    // 出力先のフォルダが無い場合に備えて作成しておく
    const std::filesystem::path filePath(path);
    if (filePath.has_parent_path())
    {
        std::error_code ec;
        std::filesystem::create_directories(filePath.parent_path(), ec);
    }

    std::ofstream file(path);
    if (!file.is_open())
    {
        std::cout << "[Graphics] Failed to write config: " << path << std::endl;
        return false;
    }

    const auto& l = LightingManager::Instance().GetSettings();

    json j;
    j["lighting"] = {
        { "timeOfDay",         l.timeOfDay },
        { "sunIntensityScale", l.sunIntensityScale },
        { "ambientScale",      l.ambientScale },
        { "specularStrength",  l.specularStrength }
    };

    if (PostProcess* pp = PostProcessAccess::Get())
    {
        const auto& p = pp->GetSettings();
        j["postProcess"] = {
            { "enabled",             p.enabled },
            { "bloomThreshold",      p.bloomThreshold },
            { "bloomKnee",           p.bloomKnee },
            { "bloomIntensity",      p.bloomIntensity },
            { "bloomStretch",        p.bloomStretch },
            { "exposure",            p.exposure },
            { "saturation",          p.saturation },
            { "contrast",            p.contrast },
            { "speedBlurScale",      p.speedBlurScale },
            { "blurInnerRadius",     p.blurInnerRadius },
            { "chromaticAberration", p.chromaticAberration },
        };
    }

    file << std::setw(4) << j << std::endl;
    std::cout << "[Graphics] Config saved: " << path << std::endl;
    return true;
}