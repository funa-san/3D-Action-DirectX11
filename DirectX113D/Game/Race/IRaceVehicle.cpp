#include "IRaceVehicle.h"

RaceOrderKey RaceOrder::MakeKey(const IRaceVehicle& car)
{
    return { car.GetRaceProgress(), car.IsFinished(), car.GetFinishTimeMs(), car.GetId() };
}

bool RaceOrder::IsAhead(const RaceOrderKey& a, const RaceOrderKey& b)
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
