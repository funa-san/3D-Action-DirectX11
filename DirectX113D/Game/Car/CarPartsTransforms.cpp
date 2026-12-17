#include "CarPartsTransforms.h"

CarPartsTransforms MakeCarPartsTransforms(const std::map<std::string, TransformData>& transforms)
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
