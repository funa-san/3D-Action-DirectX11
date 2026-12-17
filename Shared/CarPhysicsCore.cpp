#include "CarPhysicsCore.h"

#include <cmath>
#include <cstring>

namespace CarPhysicsCore
{
    uint32_t HashParams(const CarPhysicsParams& params)
    {
        // 1バイトずつ混ぜて掛けるだけの軽いハッシュ。暗号用ではなく、設定の食い違いを見つけるためのもの
        constexpr uint32_t FNV_OFFSET_BASIS = 2166136261u;
        constexpr uint32_t FNV_PRIME = 16777619u;

        uint32_t hash = FNV_OFFSET_BASIS;

        // 構造体を丸ごと読むとパディングまで混ざりうるので、値を1つずつ決まった順に足す
        const auto add = [&hash](float value)
            {
                uint32_t bits = 0;
                std::memcpy(&bits, &value, sizeof(bits));
                for (int i = 0; i < 4; ++i)
                {
                    hash ^= (bits >> (i * 8)) & 0xFFu;
                    hash *= FNV_PRIME;
                }
            };

        add(params.acceleration);
        add(params.maxSpeed);
        add(params.turnSpeed);
        add(params.normalFriction);
        add(params.driftFriction);
        add(params.handbrakeFriction);
        add(params.driftOversteer);
        add(params.handbrakeDrag);
        return hash;
    }

    void StdSinCos::operator()(float radians, float& s, float& c) const
    {
        s = std::sin(radians);
        c = std::cos(radians);
    }
}
