#include "GameSceneUILayout.h"

#include <fstream>
#include <iomanip>
#include <iostream>
#include <nlohmann/json.hpp>

using json = nlohmann::json;

GameSceneUILayout GameSceneUILayout::LoadOrDefault(const std::string& path)
{
    GameSceneUILayout layout;

    std::ifstream file(path);
    if (!file.is_open())
    {
        std::cout << "[UI] Layout config not found (" << path << "). Using defaults." << std::endl;
        return layout;
    }

    json j;
    try { file >> j; }
    catch (const std::exception& e)
    {
        // 壊れていても既定値で起動できるようにする
        std::cout << "[UI] Failed to parse layout config: " << e.what() << std::endl;
        return GameSceneUILayout{};
    }

    if (j.contains("lap"))
    {
        layout.lapPos.x = j["lap"].value("posX", layout.lapPos.x);
        layout.lapPos.y = j["lap"].value("posY", layout.lapPos.y);
        layout.lapScale = j["lap"].value("scale", layout.lapScale);
        layout.lapSlashOffset.x = j["lap"].value("slashOffsetX", layout.lapSlashOffset.x);
        layout.lapSlashOffset.y = j["lap"].value("slashOffsetY", layout.lapSlashOffset.y);
        layout.lapMaxOffset.x = j["lap"].value("maxOffsetX", layout.lapMaxOffset.x);
        layout.lapMaxOffset.y = j["lap"].value("maxOffsetY", layout.lapMaxOffset.y);
    }

    if (j.contains("speed"))
    {
        layout.speedPos.x = j["speed"].value("posX", layout.speedPos.x);
        layout.speedPos.y = j["speed"].value("posY", layout.speedPos.y);
        layout.speedScale = j["speed"].value("scale", layout.speedScale);
        layout.speedSpacing = j["speed"].value("spacing", layout.speedSpacing);
    }

    if (j.contains("rank"))
    {
        layout.rankPos.x = j["rank"].value("posX", layout.rankPos.x);
        layout.rankPos.y = j["rank"].value("posY", layout.rankPos.y);
        layout.rankScale = j["rank"].value("scale", layout.rankScale);
    }

    if (j.contains("countdown"))
    {
        layout.countdownPos.x = j["countdown"].value("posX", layout.countdownPos.x);
        layout.countdownPos.y = j["countdown"].value("posY", layout.countdownPos.y);
        layout.countdownBaseScale = j["countdown"].value("scale", layout.countdownBaseScale);
        layout.goOffset.x = j["countdown"].value("goOffsetX", layout.goOffset.x);
        layout.goOffset.y = j["countdown"].value("goOffsetY", layout.goOffset.y);
    }

    if (j.contains("goal"))
    {
        layout.goalPos.x = j["goal"].value("posX", layout.goalPos.x);
        layout.goalPos.y = j["goal"].value("posY", layout.goalPos.y);
        layout.goalScale = j["goal"].value("scale", layout.goalScale);
        layout.goalOffset.x = j["goal"].value("offsetX", layout.goalOffset.x);
        layout.goalOffset.y = j["goal"].value("offsetY", layout.goalOffset.y);
    }

    if (j.contains("result"))
    {
        for (int i = 0; i < 4; ++i)
        {
            const std::string suffix = std::to_string(i + 1);

            layout.resultRankPos[i].x = j["result"].value("posX" + suffix, layout.resultRankPos[i].x);
            layout.resultRankPos[i].y = j["result"].value("posY" + suffix, layout.resultRankPos[i].y);

            layout.resultPlayerOffset[i].x = j["result"].value("playerOffsetX" + suffix, layout.resultPlayerOffset[i].x);
            layout.resultPlayerOffset[i].y = j["result"].value("playerOffsetY" + suffix, layout.resultPlayerOffset[i].y);
            layout.resultPlayerScale[i] = j["result"].value("playerScale" + suffix, layout.resultPlayerScale[i]);

            layout.resultTimeOffset[i].x = j["result"].value("timeOffsetX" + suffix, layout.resultTimeOffset[i].x);
            layout.resultTimeOffset[i].y = j["result"].value("timeOffsetY" + suffix, layout.resultTimeOffset[i].y);
            layout.resultTimeScale[i] = j["result"].value("timeScale" + suffix, layout.resultTimeScale[i]);
            layout.resultTimeSpacing[i] = j["result"].value("timeSpacing" + suffix, layout.resultTimeSpacing[i]);
        }
        layout.resultBarScale = j["result"].value("barScale", layout.resultBarScale);
    }

    if (j.contains("resultSelect"))
    {
        layout.selectBasePos.x = j["resultSelect"].value("posX", layout.selectBasePos.x);
        layout.selectBasePos.y = j["resultSelect"].value("posY", layout.selectBasePos.y);
        layout.selectSpacing = j["resultSelect"].value("spacing", layout.selectSpacing);
        layout.selectScale = j["resultSelect"].value("scale", layout.selectScale);
    }

    return layout;
}

bool GameSceneUILayout::Save(const std::string& path) const
{
    json j;

    j["lap"]["posX"] = lapPos.x;
    j["lap"]["posY"] = lapPos.y;
    j["lap"]["scale"] = lapScale;
    j["lap"]["slashOffsetX"] = lapSlashOffset.x;
    j["lap"]["slashOffsetY"] = lapSlashOffset.y;
    j["lap"]["maxOffsetX"] = lapMaxOffset.x;
    j["lap"]["maxOffsetY"] = lapMaxOffset.y;

    j["speed"]["posX"] = speedPos.x;
    j["speed"]["posY"] = speedPos.y;
    j["speed"]["scale"] = speedScale;
    j["speed"]["spacing"] = speedSpacing;

    j["rank"]["posX"] = rankPos.x;
    j["rank"]["posY"] = rankPos.y;
    j["rank"]["scale"] = rankScale;

    j["countdown"]["posX"] = countdownPos.x;
    j["countdown"]["posY"] = countdownPos.y;
    j["countdown"]["scale"] = countdownBaseScale;
    j["countdown"]["goOffsetX"] = goOffset.x;
    j["countdown"]["goOffsetY"] = goOffset.y;

    j["goal"]["posX"] = goalPos.x;
    j["goal"]["posY"] = goalPos.y;
    j["goal"]["scale"] = goalScale;
    j["goal"]["offsetX"] = goalOffset.x;
    j["goal"]["offsetY"] = goalOffset.y;

    for (int i = 0; i < 4; ++i)
    {
        const std::string suffix = std::to_string(i + 1);

        j["result"]["posX" + suffix] = resultRankPos[i].x;
        j["result"]["posY" + suffix] = resultRankPos[i].y;

        j["result"]["playerOffsetX" + suffix] = resultPlayerOffset[i].x;
        j["result"]["playerOffsetY" + suffix] = resultPlayerOffset[i].y;
        j["result"]["playerScale" + suffix] = resultPlayerScale[i];

        j["result"]["timeOffsetX" + suffix] = resultTimeOffset[i].x;
        j["result"]["timeOffsetY" + suffix] = resultTimeOffset[i].y;
        j["result"]["timeScale" + suffix] = resultTimeScale[i];
        j["result"]["timeSpacing" + suffix] = resultTimeSpacing[i];
    }
    j["result"]["barScale"] = resultBarScale;

    j["resultSelect"]["posX"] = selectBasePos.x;
    j["resultSelect"]["posY"] = selectBasePos.y;
    j["resultSelect"]["spacing"] = selectSpacing;
    j["resultSelect"]["scale"] = selectScale;

    std::ofstream file(path);
    if (!file.is_open())
    {
        std::cout << "[UI] Failed to write layout config: " << path << std::endl;
        return false;
    }

    file << std::setw(4) << j << std::endl;
    return true;
}