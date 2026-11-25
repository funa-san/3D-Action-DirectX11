/**
 * @file CarPartsTransforms.h
 * @brief 車体と4つのタイヤの、車の中での位置・向き・大きさ（どの車も同じ並び）
 */
#pragma once
#include "Engine/Utility/TransformData.h"

#include <map>
#include <string>

 /// @brief 車のパーツの名前（transform.json の項目名）
namespace CarPartNames
{
    constexpr const char* BODY = "Car";
    constexpr const char* WHEEL_FL = "Wheel_FL";
    constexpr const char* WHEEL_FR = "Wheel_FR";
    constexpr const char* WHEEL_RL = "Wheel_RL";
    constexpr const char* WHEEL_RR = "Wheel_RR";
}

/// @brief 車体と各タイヤの、車の中での姿勢
struct CarPartsTransforms
{
    TransformData body;
    TransformData wheelFL;
    TransformData wheelFR;
    TransformData wheelRL;
    TransformData wheelRR;
};

/**
 * @brief 名前ごとの姿勢（transform.json の中身）から、車のパーツの姿勢を取り出す
 * @param transforms 名前ごとの姿勢
 * @return 車のパーツの姿勢（無いパーツは既定の姿勢）
 */
inline CarPartsTransforms MakeCarPartsTransforms(const std::map<std::string, TransformData>& transforms)
{
    const auto find = [&transforms](const char* name)
        {
            const auto it = transforms.find(name);
            return (it != transforms.end()) ? it->second : TransformData{};
        };

    CarPartsTransforms parts;
    parts.body = find(CarPartNames::BODY);
    parts.wheelFL = find(CarPartNames::WHEEL_FL);
    parts.wheelFR = find(CarPartNames::WHEEL_FR);
    parts.wheelRL = find(CarPartNames::WHEEL_RL);
    parts.wheelRR = find(CarPartNames::WHEEL_RR);
    return parts;
}