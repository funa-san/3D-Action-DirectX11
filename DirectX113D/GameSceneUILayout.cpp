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

    // UI2 で足した部品（書かれていない項目は既定値のまま）
    const auto readF2 = [](const json& node, const char* key, DirectX::XMFLOAT2& v)
        {
            if (!node.contains(key) || !node[key].is_array() || node[key].size() != 2) return;
            v.x = node[key][0].get<float>();
            v.y = node[key][1].get<float>();
        };
    if (j.contains("ui2") && j["ui2"].is_object())
    {
        const json& u = j["ui2"];
        layout.plateAlpha = u.value("plateAlpha", layout.plateAlpha);
        layout.labelScale = u.value("labelScale", layout.labelScale);
        readF2(u, "lapPlatePos", layout.lapPlatePos);
        readF2(u, "lapPlateScale", layout.lapPlateScale);
        readF2(u, "lapLabelPos", layout.lapLabelPos);
        readF2(u, "speedPlatePos", layout.speedPlatePos);
        readF2(u, "speedPlateScale", layout.speedPlateScale);
        readF2(u, "speedUnitPos", layout.speedUnitPos);
        readF2(u, "speedBarPos", layout.speedBarPos);
        layout.speedBarSpacing = u.value("speedBarSpacing", layout.speedBarSpacing);
        layout.speedBarScale = u.value("speedBarScale", layout.speedBarScale);
        readF2(u, "rankPlatePos", layout.rankPlatePos);
        readF2(u, "rankPlateScale", layout.rankPlateScale);
        readF2(u, "standingsPos", layout.standingsPos);
        layout.standingsRowSpacing = u.value("standingsRowSpacing", layout.standingsRowSpacing);
        layout.standingsRowShift = u.value("standingsRowShift", layout.standingsRowShift);
        readF2(u, "standingsPlateScale", layout.standingsPlateScale);
        layout.standingsDigitScale = u.value("standingsDigitScale", layout.standingsDigitScale);
        layout.standingsChipScale = u.value("standingsChipScale", layout.standingsChipScale);
        layout.standingsLinkX = u.value("standingsLinkX", layout.standingsLinkX);
        layout.standingsTextScale = u.value("standingsTextScale", layout.standingsTextScale);
        readF2(u, "itemPos", layout.itemPos);
        readF2(u, "itemPlateScale", layout.itemPlateScale);
        layout.itemIconScale = u.value("itemIconScale", layout.itemIconScale);
        layout.itemTextScale = u.value("itemTextScale", layout.itemTextScale);
        readF2(u, "itemNoticeOffset", layout.itemNoticeOffset);
        readF2(u, "comparePos", layout.comparePos);
        layout.compareScale = u.value("compareScale", layout.compareScale);
        readF2(u, "bandPos", layout.bandPos);
        readF2(u, "bandScale", layout.bandScale);
        layout.bandRotationDeg = u.value("bandRotationDeg", layout.bandRotationDeg);
        layout.resultDimAlpha = u.value("resultDimAlpha", layout.resultDimAlpha);
        readF2(u, "resultYouOffset", layout.resultYouOffset);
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

    const auto f2 = [](const DirectX::XMFLOAT2& v) { return json::array({ v.x, v.y }); };
    json& u = j["ui2"];
    u["plateAlpha"] = plateAlpha;
    u["labelScale"] = labelScale;
    u["lapPlatePos"] = f2(lapPlatePos);
    u["lapPlateScale"] = f2(lapPlateScale);
    u["lapLabelPos"] = f2(lapLabelPos);
    u["speedPlatePos"] = f2(speedPlatePos);
    u["speedPlateScale"] = f2(speedPlateScale);
    u["speedUnitPos"] = f2(speedUnitPos);
    u["speedBarPos"] = f2(speedBarPos);
    u["speedBarSpacing"] = speedBarSpacing;
    u["speedBarScale"] = speedBarScale;
    u["rankPlatePos"] = f2(rankPlatePos);
    u["rankPlateScale"] = f2(rankPlateScale);
    u["standingsPos"] = f2(standingsPos);
    u["standingsRowSpacing"] = standingsRowSpacing;
    u["standingsRowShift"] = standingsRowShift;
    u["standingsPlateScale"] = f2(standingsPlateScale);
    u["standingsDigitScale"] = standingsDigitScale;
    u["standingsChipScale"] = standingsChipScale;
    u["standingsLinkX"] = standingsLinkX;
    u["standingsTextScale"] = standingsTextScale;
    u["itemPos"] = f2(itemPos);
    u["itemPlateScale"] = f2(itemPlateScale);
    u["itemIconScale"] = itemIconScale;
    u["itemTextScale"] = itemTextScale;
    u["itemNoticeOffset"] = f2(itemNoticeOffset);
    u["comparePos"] = f2(comparePos);
    u["compareScale"] = compareScale;
    u["bandPos"] = f2(bandPos);
    u["bandScale"] = f2(bandScale);
    u["bandRotationDeg"] = bandRotationDeg;
    u["resultDimAlpha"] = resultDimAlpha;
    u["resultYouOffset"] = f2(resultYouOffset);

    std::ofstream file(path);
    if (!file.is_open())
    {
        std::cout << "[UI] Failed to write layout config: " << path << std::endl;
        return false;
    }

    file << std::setw(4) << j << std::endl;
    return true;
}