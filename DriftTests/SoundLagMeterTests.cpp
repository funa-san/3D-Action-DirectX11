/**
 * @file SoundLagMeterTests.cpp
 * @brief 他車の音のずれの測り方（SoundLagMeter）のテスト：本当の音より遅れて鳴った分を ms で出す
 */
#include <CppUnitTest.h>

#include "Game/RemoteCar/SoundLagMeter.h"

#include <cmath>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace SoundLagMeterTests
{
    constexpr uint32_t T0 = 100'000;  ///< 測り始める時刻
    constexpr uint32_t FRAME_MS = 16; ///< 1フレーム
    constexpr uint8_t CAR = 2;

    using Track = SoundLagMeter::Track;
    using Voice = SoundLagMeter::Voice;

    /// @brief 正解は onMs から offMs まで鳴り、比べる側は lagMs だけ遅れて同じように鳴る音を、フレームごとに渡す
    void FeedDelayedPulse(SoundLagMeter& meter, Track track, uint32_t onMs, uint32_t offMs, uint32_t lagMs, uint32_t endMs)
    {
        for (uint32_t t = T0; t <= endMs; t += FRAME_MS)
        {
            const float truth = (t >= onMs && t < offMs) ? 1.0f : 0.0f;
            const float delayed = (t >= onMs + lagMs && t < offMs + lagMs) ? 1.0f : 0.0f;
            meter.Observe(CAR, Voice::Accel, track, truth, delayed, t);
        }
    }

    TEST_CLASS(LagTests)
    {
    public:
        TEST_METHOD(DelayedSoundShowsThePositiveLag)
        {
            SoundLagMeter meter;
            const uint32_t on = T0 + 160;
            const uint32_t off = T0 + 800;
            FeedDelayedPulse(meter, Track::Raw, on, off, 192, T0 + 1500);

            const SoundLagMeter::Stats stats = meter.GetStats(Track::Raw, T0 + 1500);
            Assert::AreEqual(2, stats.count, L"鳴り始めと止み始めの 2 回");
            Assert::AreEqual(192.0f, stats.averageMs, 0.001f, L"遅れた分（フレームの区切りに合わせた 192ms）");
            Assert::AreEqual(192, stats.maxMs);
        }

        TEST_METHOD(SameTimingIsZero)
        {
            SoundLagMeter meter;
            FeedDelayedPulse(meter, Track::Synced, T0 + 160, T0 + 800, 0, T0 + 1500);

            const SoundLagMeter::Stats stats = meter.GetStats(Track::Synced, T0 + 1500);
            Assert::AreEqual(2, stats.count);
            Assert::AreEqual(0.0f, stats.averageMs, 0.001f, L"同じ時刻に鳴れば 0");
        }

        TEST_METHOD(EarlierSoundIsNegative)
        {
            // 比べる側が先に鳴った時（正解が後から越える）は −
            SoundLagMeter meter;
            for (uint32_t t = T0; t <= T0 + 1000; t += FRAME_MS)
            {
                const float truth = (t >= T0 + 320) ? 1.0f : 0.0f;
                const float early = (t >= T0 + 240) ? 1.0f : 0.0f;
                meter.Observe(CAR, Voice::Curve, Track::Synced, truth, early, t);
            }

            const SoundLagMeter::Stats stats = meter.GetStats(Track::Synced, T0 + 1000);
            Assert::AreEqual(1, stats.count);
            Assert::AreEqual(-80, stats.lastMs, L"80ms 先に鳴った");
        }

        TEST_METHOD(TracksAreMeasuredSeparately)
        {
            SoundLagMeter meter;
            FeedDelayedPulse(meter, Track::Synced, T0 + 160, T0 + 800, 32, T0 + 1500);
            FeedDelayedPulse(meter, Track::Raw, T0 + 160, T0 + 800, 208, T0 + 1500);

            Assert::AreEqual(32.0f, meter.GetStats(Track::Synced, T0 + 1500).averageMs, 0.001f, L"同期ありは同期ありだけ");
            Assert::AreEqual(208.0f, meter.GetStats(Track::Raw, T0 + 1500).averageMs, 0.001f, L"同期なしは同期なしだけ");
        }

        TEST_METHOD(UnmatchedCrossingIsNotCounted)
        {
            // 比べる側が一度も鳴らなければ（短い操作で半分まで届かなかった時など）、組にしない
            SoundLagMeter meter;
            for (uint32_t t = T0; t <= T0 + 3000; t += FRAME_MS)
            {
                const float truth = (t >= T0 + 160 && t < T0 + 400) ? 1.0f : 0.0f;
                meter.Observe(CAR, Voice::Accel, Track::Raw, truth, 0.0f, t);
            }
            Assert::AreEqual(0, meter.GetStats(Track::Raw, T0 + 3000).count);
        }

        TEST_METHOD(OldSamplesAreNotCounted)
        {
            SoundLagMeter meter;
            FeedDelayedPulse(meter, Track::Raw, T0 + 160, T0 + 800, 96, T0 + 1500);

            const uint32_t later = T0 + 1500 + SoundLagMeter::KEEP_MS + 1000;
            Assert::AreEqual(0, meter.GetStats(Track::Raw, later).count, L"直近 10 秒より前のずれは数えない");
        }

        TEST_METHOD(ForgetCarDropsHalfPairedCrossing)
        {
            // 正解だけ鳴り始めた所で車がいなくなったら、戻ってきた後に別の音と組にしない
            SoundLagMeter meter;
            meter.Observe(CAR, Voice::Accel, Track::Raw, 0.0f, 0.0f, T0);
            meter.Observe(CAR, Voice::Accel, Track::Raw, 1.0f, 0.0f, T0 + FRAME_MS);
            meter.ForgetCar(CAR);

            meter.Observe(CAR, Voice::Accel, Track::Raw, 1.0f, 0.0f, T0 + FRAME_MS * 2);
            meter.Observe(CAR, Voice::Accel, Track::Raw, 1.0f, 1.0f, T0 + FRAME_MS * 3);
            Assert::AreEqual(0, meter.GetStats(Track::Raw, T0 + FRAME_MS * 3).count);
        }
    };
}
