/**
 * @file ClockSyncTests.cpp
 * @brief クライアントの時計合わせ（DirectX113D/ClockSync）のテスト
 * @details
 * 時計合わせはすべての同期の土台（GO の瞬間・他車の先読み・アイテムの触った時刻）。
 * 遅延の揺れ・行きと帰りの偏り・32bit の一周を、本物の回線を使わずに作って確かめる
 */
#include "Support/TestHelpers.h"
#include "Network/Session/ClockSync.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace ClockSyncTests
{
    /// @brief サーバーの時計はクライアントよりこれだけ進んでいる（テストの正解）
    constexpr uint32_t TRUE_OFFSET_MS = 5000;

    /**
     * @brief 1回の Ping の往復を再現して、時計合わせに渡す
     * @param clock 時計合わせ
     * @param sendLocalMs 送った時刻（クライアントの時計）
     * @param outboundMs 行きにかかった時間
     * @param returnMs 帰りにかかった時間
     * @return 受け取った時刻（クライアントの時計）
     */
    uint32_t RoundTrip(ClockSync& clock, uint32_t sendLocalMs, uint32_t outboundMs, uint32_t returnMs)
    {
        const uint32_t serverMs = sendLocalMs + outboundMs + TRUE_OFFSET_MS;
        const uint32_t receivedLocalMs = sendLocalMs + outboundMs + returnMs;
        clock.AddSample(TestHelpers::MakePingReply(sendLocalMs, serverMs), receivedLocalMs);
        return receivedLocalMs;
    }

    TEST_CLASS(ClockSyncTests)
    {
    public:
        TEST_METHOD(EstimatesOffsetFromSymmetricRoundTrip)
        {
            ClockSync clock;
            Assert::IsFalse(clock.IsSynced());

            RoundTrip(clock, 1000, 20, 20);

            Assert::IsTrue(clock.IsSynced());
            Assert::AreEqual(static_cast<int32_t>(TRUE_OFFSET_MS), clock.GetOffsetMs());
            Assert::AreEqual(40u, clock.GetBestRttMs());
            Assert::AreEqual(2000u + TRUE_OFFSET_MS, clock.ToServerMs(2000));
        }

        TEST_METHOD(PrefersSampleWithSmallestRtt)
        {
            // 行き 150ms・帰り 50ms の偏った往復は、真ん中で受け取ったとみなすと 50ms ずれる。
            // RTT が小さいほど偏りの余地も小さいので、後から来た RTT 20ms の方を信じるはず
            ClockSync clock;
            RoundTrip(clock, 1000, 150, 50);
            Assert::AreEqual(static_cast<int32_t>(TRUE_OFFSET_MS + 50), clock.GetTargetOffsetMs());

            RoundTrip(clock, 2000, 10, 10);
            Assert::AreEqual(static_cast<int32_t>(TRUE_OFFSET_MS), clock.GetTargetOffsetMs());
            Assert::AreEqual(20u, clock.GetBestRttMs());
        }

        TEST_METHOD(SlewsTowardNewEstimateInsteadOfJumping)
        {
            // 使う時差が一気に変わると、他車の先読みの時間も一気に変わって車が跳ねる。1秒に 5ms ずつ寄せるはず
            ClockSync clock;
            clock.Update(1000); // 寄せる量を数え始める時刻を決めておく（まだ同期していないので何も変わらない）

            RoundTrip(clock, 1000, 150, 50); // 時差 5050 で合わせる
            RoundTrip(clock, 1200, 10, 10);  // 正しくは 5000（差 50ms は、すぐ合わせる閾値以内）
            Assert::AreEqual(static_cast<int32_t>(TRUE_OFFSET_MS + 50), clock.GetOffsetMs());

            for (uint32_t t = 1100; t <= 2000; t += 100)
            {
                clock.Update(t);
            }
            Assert::AreEqual(static_cast<int32_t>(TRUE_OFFSET_MS + 45), clock.GetOffsetMs());

            // 十分に時間が経てば正しい時差に着き、行き過ぎない
            for (uint32_t t = 2100; t <= 20000; t += 100)
            {
                clock.Update(t);
            }
            Assert::AreEqual(static_cast<int32_t>(TRUE_OFFSET_MS), clock.GetOffsetMs());
        }

        TEST_METHOD(SnapsWhenEstimateMovesFar)
        {
            // 回線の経路が変わったなどで大きくずれた時は、少しずつ寄せていると何十秒も間違った時刻を使うので、すぐ合わせる
            ClockSync clock;
            RoundTrip(clock, 1000, 10, 10);

            const uint32_t sendMs = 2000;
            const uint32_t movedServerMs = sendMs + 5 + TRUE_OFFSET_MS + 200;
            clock.AddSample(TestHelpers::MakePingReply(sendMs, movedServerMs), sendMs + 10);

            Assert::AreEqual(static_cast<int32_t>(TRUE_OFFSET_MS + 200), clock.GetOffsetMs());
        }

        TEST_METHOD(IgnoresRepliesThatTookTooLong)
        {
            ClockSync clock;
            RoundTrip(clock, 1000, 3000, 3000);
            Assert::IsFalse(clock.IsSynced());
        }

        TEST_METHOD(WorksAcross32BitWraparound)
        {
            // ローカルの時刻は 32bit で約49日ごとに一周する。一周をまたいだ往復でも、差で計算していれば正しい
            ClockSync clock;
            RoundTrip(clock, 0xFFFFFFF0u, 16, 16);

            Assert::AreEqual(static_cast<int32_t>(TRUE_OFFSET_MS), clock.GetOffsetMs());
            Assert::AreEqual(32u, clock.GetBestRttMs());
        }

        TEST_METHOD(PingsFastUntilEnoughSamples)
        {
            ClockSync clock;
            const uint32_t fastIntervalMs = clock.GetPingIntervalMs();

            for (uint32_t i = 0; i < 8; ++i)
            {
                RoundTrip(clock, 1000 + i * 100, 10, 10);
            }
            Assert::IsTrue(clock.GetPingIntervalMs() > fastIntervalMs);
        }
    };
}
