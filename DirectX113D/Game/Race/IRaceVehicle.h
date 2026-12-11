/**
 * @file IRaceVehicle.h
 * @brief レースに参加する車の共通インターフェースと、順位の決め方
 * @details 自車と他車を区別せずに順位を計算するために使う
 */
#pragma once
#include <cstdint>

class IRaceVehicle
{
public:
    virtual ~IRaceVehicle() = default;

    /// @brief スタートからの進行度（周回数単位。RACE_LAP_COUNT に届いたらゴール）
    virtual float GetRaceProgress() const = 0;

    /// @brief 車の持ち主のID
    virtual uint8_t GetId() const = 0;

    /// @brief 完走したか
    virtual bool IsFinished() const = 0;

    /// @brief ゴールした時刻（このPCの物理の時計。IsFinished の時だけ意味がある）
    virtual uint32_t GetFinishTimeMs() const = 0;
};

/// @brief 順位を比べるのに使う値（右上の順位と左の順位表で、同じ決め方にするためにまとめた）
struct RaceOrderKey
{
    float progress = 0.0f;     ///< 進行度
    bool isFinished = false;   ///< 完走したか
    uint32_t finishTimeMs = 0; ///< ゴールした時刻
    uint8_t id = 0;            ///< 同じ時に並びを決める
};

namespace RaceOrder
{
    /// @brief 車から比べる値を取り出す
    inline RaceOrderKey MakeKey(const IRaceVehicle& car)
    {
        return { car.GetRaceProgress(), car.IsFinished(), car.GetFinishTimeMs(), car.GetId() };
    }

    /**
     * @brief a が b より前の順位か
     * @details
     * ゴールした車は、ゴールしていない車より必ず前。ゴールした車どうしは、ゴールした時刻の早い方が前。
     * ゴールした後も車は走り続けて進行度が増えるので、進行度で比べると、ゴールした後に順位が入れ替わってしまう。
     * ゴールしていない車どうしは進行度で比べ、同じなら ID の小さい方が前
     */
    inline bool IsAhead(const RaceOrderKey& a, const RaceOrderKey& b)
    {
        if (a.isFinished != b.isFinished) return a.isFinished;

        if (a.isFinished)
        {
            // 時刻は32bitで一周するので、大小ではなく差分で前後を判定する
            const int32_t diffMs = static_cast<int32_t>(a.finishTimeMs - b.finishTimeMs);
            if (diffMs != 0) return diffMs < 0;
        }
        else if (a.progress != b.progress)
        {
            return a.progress > b.progress;
        }
        return a.id < b.id;
    }
}
