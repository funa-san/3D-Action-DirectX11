/**
 * @file ClockRateMonitorTests.cpp
 * @brief 時計の進む速さの監視（スピードハック検出、DriftGameServer/ClockRateMonitor）のテスト
 * @details 本物の PC の時計を速めなくても、Ping の時刻を作れば「5% 速い時計」を再現できる
 */
#include "Support/TestHelpers.h"
#include "Validation/ClockRateMonitor.h"

#include <cmath>
#include <optional>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;
using TestHelpers::T0;

namespace ClockRateMonitorTests
{
    constexpr uint8_t CLIENT = 7;
    constexpr uint64_t PING_INTERVAL_MS = 500; ///< 同期後のクライアントの Ping 間隔

    /**
     * @brief 決まった速さで進むクライアントから、Ping を続けて送る
     * @param monitor 監視する側
     * @param durationMs 送り続ける時間（サーバーの時計で）
     * @param rate クライアントの時計の進む速さ（1.05 なら 5% 速い）
     * @param clientStartMs クライアントの時計の最初の値
     * @param jitterMs 届くまでの遅れの揺れの最大（決まった並びで揺らすので、テストは毎回同じ結果になる）
     */
    void SendPings(ClockRateMonitor& monitor, uint64_t durationMs, double rate,
        uint32_t clientStartMs = 50'000, uint32_t jitterMs = 0)
    {
        for (uint64_t elapsed = 0, i = 0; elapsed <= durationMs; elapsed += PING_INTERVAL_MS, ++i)
        {
            const uint32_t clientMs = clientStartMs + static_cast<uint32_t>(std::llround(static_cast<double>(elapsed) * rate));
            const uint64_t delayMs = 20 + (jitterMs == 0 ? 0 : (i * 37) % jitterMs);
            monitor.OnPing(CLIENT, clientMs, T0 + elapsed + delayMs);
        }
    }

    TEST_CLASS(ClockRateMonitorTests)
    {
    public:
        TEST_METHOD(NormalClockIsNotSuspicious)
        {
            ClockRateMonitor monitor;
            SendPings(monitor, 30'000, 1.0);

            const std::optional<double> error = monitor.GetRateError(CLIENT);
            Assert::IsTrue(error.has_value());
            Assert::AreEqual(0.0, *error, 1e-9);
        }

        TEST_METHOD(DetectsFivePercentFastClock)
        {
            ClockRateMonitor monitor;
            SendPings(monitor, 30'000, 1.05);

            const std::optional<double> error = monitor.GetRateError(CLIENT);
            Assert::IsTrue(error.has_value());
            Assert::AreEqual(0.05, *error, 0.001);
            Assert::IsTrue(*error > ClockRateMonitor::SUSPICIOUS_RATE);
        }

        TEST_METHOD(DoesNotJudgeBeforeEnoughTimeHasPassed)
        {
            // 短い間で測ると、遅れの揺れ数十 ms が速さの誤差として大きく出てしまう
            ClockRateMonitor monitor;
            SendPings(monitor, 10'000, 1.05);
            Assert::IsFalse(monitor.GetRateError(CLIENT).has_value());
        }

        TEST_METHOD(ToleratesDelayJitter)
        {
            // 遅れが 0〜60ms 揺れても、遅れが一番小さい Ping どうしを比べるので、普通の時計を疑わない
            ClockRateMonitor monitor;
            SendPings(monitor, 30'000, 1.0, 50'000, 60);

            const std::optional<double> error = monitor.GetRateError(CLIENT);
            Assert::IsTrue(error.has_value());
            Assert::IsTrue(std::abs(*error) < ClockRateMonitor::SUSPICIOUS_RATE);
        }

        TEST_METHOD(WorksAcrossClient32BitWraparound)
        {
            // クライアントの時刻は 32bit。測っている途中で一周しても、差で計算していれば速さは変わらない
            ClockRateMonitor monitor;
            SendPings(monitor, 30'000, 1.0, 0xFFFFC000u);

            const std::optional<double> error = monitor.GetRateError(CLIENT);
            Assert::IsTrue(error.has_value());
            Assert::AreEqual(0.0, *error, 1e-9);
        }

        TEST_METHOD(ResetForgetsClient)
        {
            ClockRateMonitor monitor;
            SendPings(monitor, 30'000, 1.05);
            monitor.ResetClient(CLIENT);
            Assert::IsFalse(monitor.GetRateError(CLIENT).has_value());
        }
    };
}
