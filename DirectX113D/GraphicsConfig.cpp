#include "GraphicsConfig.h"
#include "LightingManager.h"
#include "PostProcess.h"
#include "ParticleSystem.h"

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
            if (l.contains("skyBrightness"))     s.skyBrightness = l["skyBrightness"].get<float>();
            if (l.contains("skyHaze"))           s.skyHaze = l["skyHaze"].get<float>();
            if (l.contains("cloudsEnabled"))     s.cloudsEnabled = l["cloudsEnabled"].get<bool>();
            if (l.contains("cloudCoverage"))     s.cloudCoverage = l["cloudCoverage"].get<float>();
            if (l.contains("cloudSizeKm"))       s.cloudSizeKm = l["cloudSizeKm"].get<float>();
            if (l.contains("cloudDensity"))      s.cloudDensity = l["cloudDensity"].get<float>();
            if (l.contains("cloudWindSpeed"))    s.cloudWindSpeed = l["cloudWindSpeed"].get<float>();
            if (l.contains("cloudSeed"))         s.cloudSeed = l["cloudSeed"].get<float>();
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
            if (p.contains("blurOuterRadius"))     s.blurOuterRadius = p["blurOuterRadius"].get<float>();
            if (p.contains("chromaticAberration")) s.chromaticAberration = p["chromaticAberration"].get<float>();
            if (p.contains("speedBlurStart"))      s.speedBlurStart = p["speedBlurStart"].get<float>();
            if (p.contains("speedBlurCurve"))      s.speedBlurCurve = p["speedBlurCurve"].get<float>();
            if (p.contains("boostBlur"))           s.boostBlur = p["boostBlur"].get<float>();
            if (p.contains("boostChromatic"))      s.boostChromatic = p["boostChromatic"].get<float>();
            if (p.contains("speedLineStrength"))   s.speedLineStrength = p["speedLineStrength"].get<float>();
            if (p.contains("boostSpeedLines"))     s.boostSpeedLines = p["boostSpeedLines"].get<float>();
            if (p.contains("speedLineDensity"))    s.speedLineDensity = p["speedLineDensity"].get<float>();
            if (p.contains("gradeStrength"))       s.gradeStrength = p["gradeStrength"].get<float>();
        }

        if (j.contains("tireSmoke"))
        {
            const auto& t = j["tireSmoke"];
            auto& s = ParticleSystem::Instance().GetSmokeSettings();

            if (t.contains("emitPerSec"))    s.emitPerSec = t["emitPerSec"].get<float>();
            if (t.contains("opacity"))       s.opacity = t["opacity"].get<float>();
            if (t.contains("sizeScale"))     s.sizeScale = t["sizeScale"].get<float>();
            if (t.contains("lifeScale"))     s.lifeScale = t["lifeScale"].get<float>();
            if (t.contains("offsetOutward")) s.offsetOutward = t["offsetOutward"].get<float>();
            if (t.contains("offsetForward")) s.offsetForward = t["offsetForward"].get<float>();
            if (t.contains("offsetUp"))      s.offsetUp = t["offsetUp"].get<float>();
            if (t.contains("spread"))        s.spread = t["spread"].get<float>();
            if (t.contains("trailFactor"))   s.trailFactor = t["trailFactor"].get<float>();
            if (t.contains("riseScale"))     s.riseScale = t["riseScale"].get<float>();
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

    // すべての項目を j に入れ終わってから、最後に1回だけ書き出す
    // （以前は書き出しの後にスモークを足していたため、スモークの設定がファイルに残っていなかった）
    json j;

    const auto& l = LightingManager::Instance().GetSettings();
    j["lighting"] = {
     { "timeOfDay",         l.timeOfDay },
     { "sunIntensityScale", l.sunIntensityScale },
     { "ambientScale",      l.ambientScale },
     { "specularStrength",  l.specularStrength },
     { "skyBrightness",     l.skyBrightness },
     { "skyHaze",           l.skyHaze },
     { "cloudsEnabled",     l.cloudsEnabled },
     { "cloudCoverage",     l.cloudCoverage },
     { "cloudSizeKm",       l.cloudSizeKm },
     { "cloudDensity",      l.cloudDensity },
     { "cloudWindSpeed",    l.cloudWindSpeed },
     { "cloudSeed",         l.cloudSeed }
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
            { "blurOuterRadius",     p.blurOuterRadius },
            { "chromaticAberration", p.chromaticAberration },
            { "gradeStrength",       p.gradeStrength },
            { "speedBlurStart",      p.speedBlurStart },
            { "speedBlurCurve",      p.speedBlurCurve },
            { "boostBlur",           p.boostBlur },
            { "boostChromatic",      p.boostChromatic },
            { "speedLineStrength",   p.speedLineStrength },
            { "boostSpeedLines",     p.boostSpeedLines },
            { "speedLineDensity",    p.speedLineDensity },
        };
    }

    const auto& smoke = ParticleSystem::Instance().GetSmokeSettings();
    j["tireSmoke"] = {
        { "emitPerSec",    smoke.emitPerSec },
        { "opacity",       smoke.opacity },
        { "sizeScale",     smoke.sizeScale },
        { "lifeScale",     smoke.lifeScale },
        { "offsetOutward", smoke.offsetOutward },
        { "offsetForward", smoke.offsetForward },
        { "offsetUp",      smoke.offsetUp },
        { "spread",        smoke.spread },
        { "trailFactor",   smoke.trailFactor },
        { "riseScale",     smoke.riseScale }
    };

    file << std::setw(4) << j << std::endl;

    std::cout << "[Graphics] Config saved: " << path << std::endl;
    return true;
}