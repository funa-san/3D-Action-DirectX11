#include "Game/RemoteCar/SoundLagMeter.h"

#include <algorithm>
#include <cstdlib>
#include <iterator>

namespace
{
    /// @brief 時刻 a が b より前か（32bit で一周するので差で比べる）
    bool IsBefore(uint32_t a, uint32_t b) { return static_cast<int32_t>(a - b) < 0; }

    /// @brief 音量が半分を越えた・下回ったか
    bool Crossed(float prev, float now, bool& isRising)
    {
        if (prev < SoundLagMeter::THRESHOLD && now >= SoundLagMeter::THRESHOLD) { isRising = true; return true; }
        if (prev >= SoundLagMeter::THRESHOLD && now < SoundLagMeter::THRESHOLD) { isRising = false; return true; }
        return false;
    }
}

void SoundLagMeter::Observe(uint8_t carId, Voice voice, Track track, float truthVolume, float trackVolume, uint32_t nowMs)
{
    Lane& lane = m_lanes[LaneKey{ carId, static_cast<int>(voice), static_cast<int>(track) }];

    // 初めのフレームは、越えたかを決められない（前の音量が無い）
    if (!lane.hasPrev)
    {
        lane.hasPrev = true;
        lane.prevTruth = truthVolume;
        lane.prevTrack = trackVolume;
        return;
    }

    DropOld(lane.pendingTruth, nowMs);
    DropOld(lane.pendingTrack, nowMs);

    bool isRising = false;
    if (Crossed(lane.prevTruth, truthVolume, isRising)) Pair(lane, track, { nowMs, isRising }, true);
    if (Crossed(lane.prevTrack, trackVolume, isRising)) Pair(lane, track, { nowMs, isRising }, false);

    lane.prevTruth = truthVolume;
    lane.prevTrack = trackVolume;
}

void SoundLagMeter::Pair(Lane& lane, Track track, const Crossing& crossing, bool isTruth)
{
    // 相手の側で待っている、同じ向き（鳴り始めどうし・止み始めどうし）のうち、いちばん古いものと組にする
    std::deque<Crossing>& other = isTruth ? lane.pendingTrack : lane.pendingTruth;
    const auto it = std::find_if(other.begin(), other.end(),
        [&](const Crossing& waiting) { return waiting.isRising == crossing.isRising; });

    if (it == other.end())
    {
        (isTruth ? lane.pendingTruth : lane.pendingTrack).push_back(crossing);
        return;
    }

    // 比べる側の時刻 − 正解の時刻（+ なら遅れて鳴った）
    const uint32_t truthMs = isTruth ? crossing.timeMs : it->timeMs;
    const uint32_t trackMs = isTruth ? it->timeMs : crossing.timeMs;
    const int lagMs = static_cast<int32_t>(trackMs - truthMs);

    // 組にした相手より前に待っていたもの（向きが違うもの）は、もう組にならないので捨てる（順番が入れ替わって組まないように）
    other.erase(other.begin(), std::next(it));

    std::deque<Sample>& samples = m_samples[static_cast<size_t>(track)];
    samples.push_back({ crossing.timeMs, lagMs });

    // 平均を出す期間より古いものは捨てる（ずっと走っていても増え続けないように）
    while (!samples.empty() && IsBefore(samples.front().timeMs + KEEP_MS, crossing.timeMs)) samples.pop_front();
}

void SoundLagMeter::DropOld(std::deque<Crossing>& crossings, uint32_t nowMs)
{
    while (!crossings.empty() && IsBefore(crossings.front().timeMs + PAIR_WINDOW_MS, nowMs))
    {
        crossings.pop_front();
    }
}

void SoundLagMeter::ForgetCar(uint8_t carId)
{
    for (auto it = m_lanes.begin(); it != m_lanes.end();)
    {
        it = (std::get<0>(it->first) == carId) ? m_lanes.erase(it) : std::next(it);
    }
}

void SoundLagMeter::Clear()
{
    m_lanes.clear();
    for (auto& samples : m_samples) samples.clear();
}

SoundLagMeter::Stats SoundLagMeter::GetStats(Track track, uint32_t nowMs) const
{
    Stats stats;
    const std::deque<Sample>& samples = m_samples[static_cast<size_t>(track)];

    long long sum = 0;
    bool hasMax = false;
    for (const Sample& sample : samples)
    {
        // 直近 KEEP_MS だけ（捨てるのは測れた時なので、しばらく測れていない間の古いものは、ここで数えない）
        if (IsBefore(sample.timeMs + KEEP_MS, nowMs)) continue;

        sum += sample.lagMs;
        if (!hasMax || std::abs(sample.lagMs) > std::abs(stats.maxMs)) stats.maxMs = sample.lagMs;
        hasMax = true;
        stats.lastMs = sample.lagMs;
        ++stats.count;
    }
    if (stats.count > 0) stats.averageMs = static_cast<float>(sum) / static_cast<float>(stats.count);
    return stats;
}
