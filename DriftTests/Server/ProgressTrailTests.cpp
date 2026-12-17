/**
 * @file ProgressTrailTests.cpp
 * @brief 進行度の履歴（DriftGameServer/ProgressTrail）のテスト
 * @details アイテムの請求の「その時刻、本当に箱の近くにいたか」の根拠になる。UDP の順番の入れ替わりや古すぎる状態を残さないことを確かめる
 */
#include "Support/TestHelpers.h"
#include "Validation/ProgressTrail.h"

#include <cmath>
#include <memory>
#include <optional>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;
using TestHelpers::T0;

namespace ProgressTrailTests
{
    constexpr uint8_t CLIENT = 5;

    /// @brief サーバーの64bitの時刻を、パケットに載る下位32bitにする
    uint32_t Low32(uint64_t ms) { return static_cast<uint32_t>(ms); }

    /// @brief 計算してすぐ届いた状態を残す（届くまでの遅れ 0）
    void RecordNow(ProgressTrail& trail, uint64_t timeMs, float progress)
    {
        trail.Record(CLIENT, Low32(timeMs), progress, timeMs);
    }

    TEST_CLASS(ProgressTrailTests)
    {
    public:
        TEST_METHOD(InterpolatesBetweenSamples)
        {
            ProgressTrail trail;
            RecordNow(trail, T0, 1.0f);
            RecordNow(trail, T0 + 100, 1.1f);

            const std::optional<float> progress = trail.GetProgressAt(CLIENT, T0 + 50);
            Assert::IsTrue(progress.has_value());
            Assert::AreEqual(1.05f, *progress, 1e-5f);
        }

        TEST_METHOD(UnknownBeforeOldestSample)
        {
            ProgressTrail trail;
            RecordNow(trail, T0, 1.0f);
            Assert::IsFalse(trail.GetProgressAt(CLIENT, T0 - 1).has_value());
        }

        TEST_METHOD(HoldsLatestValueOnlyForShortTime)
        {
            // 請求は TCP、座標は UDP。触った瞬間の座標より先に請求が届くことがあるので、少しの間は最後の値で答える
            ProgressTrail trail;
            RecordNow(trail, T0, 1.0f);

            Assert::IsTrue(trail.GetProgressAt(CLIENT, T0 + ProgressTrail::MAX_HOLD_MS).has_value());
            Assert::IsFalse(trail.GetProgressAt(CLIENT, T0 + ProgressTrail::MAX_HOLD_MS + 1).has_value());
        }

        TEST_METHOD(DropsOutOfOrderSample)
        {
            // UDP で後から届いた古い状態を残すと、時刻の並びが崩れて補間が壊れる
            ProgressTrail trail;
            RecordNow(trail, T0 + 100, 1.1f);
            trail.Record(CLIENT, Low32(T0 + 50), 1.05f, T0 + 120);

            Assert::IsFalse(trail.GetProgressAt(CLIENT, T0 + 50).has_value());
        }

        TEST_METHOD(DropsStateThatArrivedTooLate)
        {
            ProgressTrail trail;
            const uint64_t nowMs = T0 + 10'000;
            trail.Record(CLIENT, Low32(nowMs - ProgressTrail::MAX_SAMPLE_AGE_MS - 1), 1.0f, nowMs);
            Assert::IsFalse(trail.GetProgressAt(CLIENT, nowMs).has_value());
        }

        TEST_METHOD(TreatsSlightlyFutureStateAsNow)
        {
            // 時計合わせの誤差で、サーバーの今より少し先の時刻が付いてくることがある
            ProgressTrail trail;
            trail.Record(CLIENT, Low32(T0 + 50), 1.0f, T0);
            Assert::IsTrue(trail.GetProgressAt(CLIENT, T0).has_value());

            // 誤差では説明できないほど先の時刻は残さない
            ProgressTrail other;
            other.Record(CLIENT, Low32(T0 + ProgressTrail::MAX_FUTURE_MS + 1), 1.0f, T0);
            Assert::IsFalse(other.GetProgressAt(CLIENT, T0).has_value());
        }

        TEST_METHOD(IgnoresBrokenProgress)
        {
            ProgressTrail trail;
            RecordNow(trail, T0, std::nanf(""));
            Assert::IsFalse(trail.GetProgressAt(CLIENT, T0).has_value());
        }

        TEST_METHOD(RestoresTimeAcross32BitWraparound)
        {
            // パケットの時刻は下位32bitだけ。サーバーの時刻が 2^32 を越えた直後でも、正しい64bitの時刻に戻す
            ProgressTrail trail;
            const uint64_t nowMs = 0x1'0000'0010ull;
            trail.Record(CLIENT, Low32(nowMs - 32), 2.0f, nowMs);

            const std::optional<float> progress = trail.GetProgressAt(CLIENT, nowMs - 32);
            Assert::IsTrue(progress.has_value());
            Assert::AreEqual(2.0f, *progress);
        }

        TEST_METHOD(KeepsOnlyRecentSamples)
        {
            ProgressTrail trail;
            constexpr int COUNT = ProgressTrail::SAMPLES_PER_CLIENT + 72;
            for (int i = 0; i < COUNT; ++i)
            {
                RecordNow(trail, T0 + 10ull * i, static_cast<float>(i));
            }

            Assert::IsFalse(trail.GetProgressAt(CLIENT, T0 + 10ull * 10).has_value());
            Assert::AreEqual(100.0f, trail.GetProgressAt(CLIENT, T0 + 10ull * 100).value(), 1e-4f);
        }

        TEST_METHOD(KnowsWhetherStateAtTimeHasArrived)
        {
            // 届いた最新の状態より後の時刻は、まだ分からない（最後の値で答えると推測になる）
            ProgressTrail trail;
            Assert::IsFalse(trail.HasStateAtOrAfter(CLIENT, T0));

            RecordNow(trail, T0 + 100, 1.0f);
            Assert::IsTrue(trail.HasStateAtOrAfter(CLIENT, T0 + 100));
            Assert::IsFalse(trail.HasStateAtOrAfter(CLIENT, T0 + 101));
        }

        TEST_METHOD(ForgetClearsClient)
        {
            ProgressTrail trail;
            RecordNow(trail, T0, 1.0f);
            trail.Forget(CLIENT);
            Assert::IsFalse(trail.GetProgressAt(CLIENT, T0).has_value());
        }
    };
}
