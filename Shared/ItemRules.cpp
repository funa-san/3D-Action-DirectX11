#include "ItemRules.h"

#include <algorithm>
#include <cmath>

float GetLapGap(float raceProgress, float lapPoint)
{
    const float lapFraction = raceProgress - std::floor(raceProgress);
    const float gap = std::abs(lapFraction - lapPoint);

    // サーバーは <winsock2.h>（windows.h の min マクロ）を読むので、括弧で囲んでマクロとして展開させない
    return (std::min)(gap, 1.0f - gap);
}
