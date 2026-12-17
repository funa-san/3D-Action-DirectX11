#include "Validation/ProgressTrail.h"

#include <cmath>

ProgressTrail::RecordResult ProgressTrail::Record(uint8_t clientId, uint32_t stateServerMs, float progress, uint64_t nowMs)
{
    if (!std::isfinite(progress)) return RecordResult::NotFinite;

    // パケットの時刻はサーバー時計の下位32bit。今との差を符号付きで取り、32bit が一周する所でも正しく戻す
    const int32_t ageMs = static_cast<int32_t>(static_cast<uint32_t>(nowMs) - stateServerMs);
    if (ageMs < -MAX_FUTURE_MS) return RecordResult::TooFuture;
    if (ageMs > MAX_SAMPLE_AGE_MS) return RecordResult::TooOld;

    // 少しだけ未来の時刻（時計合わせの誤差）は、受け取った時刻として残す
    const uint64_t safeAgeMs = (ageMs > 0) ? static_cast<uint64_t>(ageMs) : 0;
    const uint64_t timeMs = nowMs - (safeAgeMs < nowMs ? safeAgeMs : nowMs);

    Trail& trail = m_trails[clientId];

    // 時刻の順に並べておく（UDP で順番が入れ替わって届いた古い状態は残さない）
    if (trail.count > 0 && timeMs <= At(trail, trail.count - 1).timeMs) return RecordResult::OutOfOrder;

    trail.samples[trail.next] = Sample{ timeMs, progress };
    trail.next = (trail.next + 1) % SAMPLES_PER_CLIENT;
    if (trail.count < SAMPLES_PER_CLIENT) ++trail.count;
    return RecordResult::Recorded;
}

std::optional<float> ProgressTrail::GetProgressAt(uint8_t clientId, uint64_t timeMs) const
{
    const Trail& trail = m_trails[clientId];
    if (trail.count == 0) return std::nullopt;

    // 残している一番古い時刻より前は分からない
    const Sample& oldest = At(trail, 0);
    if (timeMs < oldest.timeMs) return std::nullopt;

    // 一番新しい時刻より後は、少しの間だけその値で答える
    // （請求は TCP、座標は UDP なので、触った時刻の座標より先に請求が届くことがある）
    const Sample& newest = At(trail, trail.count - 1);
    if (timeMs >= newest.timeMs)
    {
        if (timeMs - newest.timeMs > MAX_HOLD_MS) return std::nullopt;
        return newest.progress;
    }

    // 前後の2つを探して補間する（進行度は周回数を含むので、ゴールラインをまたいでも数はつながっている）
    for (int i = 1; i < trail.count; ++i)
    {
        const Sample& after = At(trail, i);
        if (timeMs > after.timeMs) continue;

        const Sample& before = At(trail, i - 1);
        const double t = static_cast<double>(timeMs - before.timeMs) / static_cast<double>(after.timeMs - before.timeMs);
        return before.progress + static_cast<float>(t) * (after.progress - before.progress);
    }
    return newest.progress;
}

bool ProgressTrail::HasStateAtOrAfter(uint8_t clientId, uint64_t timeMs) const
{
    const Trail& trail = m_trails[clientId];
    return trail.count > 0 && At(trail, trail.count - 1).timeMs >= timeMs;
}

void ProgressTrail::Forget(uint8_t clientId)
{
    m_trails[clientId] = Trail{};
}

const ProgressTrail::Sample& ProgressTrail::At(const Trail& trail, int i)
{
    const int oldestIndex = (trail.next - trail.count + SAMPLES_PER_CLIENT) % SAMPLES_PER_CLIENT;
    return trail.samples[(oldestIndex + i) % SAMPLES_PER_CLIENT];
}