/**
 * @file TimeManagerTests.cpp
 * @brief フレームの経過時間を測る時計（TimeManager）のテスト
 * @details
 * TimeManager が Singleton だった頃は、今の時刻を中で読むだけだったので、テストで時間を進められなかった。
 * 今は Application が持つ普通のクラスで、今の時刻を Update に渡せる。
 * なので「1フレーム止まった」「時計が巻き戻った」を、待たずに作って確かめられる
 */
#include <CppUnitTest.h>

#include "Engine/Core/TimeManager.h"

#include <chrono>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;
using namespace std::chrono_literals;

namespace TimeManagerTests
{
    using Clock = std::chrono::steady_clock;

    /// @brief 測り始めた時刻を返す（Init は今の時刻で測り始めるので、その直後の時刻を基準にする）
    Clock::time_point Start(TimeManager& time)
    {
        time.Init();
        const Clock::time_point start = Clock::now();
        time.Update(start); // 基準をそろえる
        return start;
    }

    TEST_CLASS(DeltaTimeTests)
    {
    public:
        TEST_METHOD(DeltaIsTheTimeSinceTheLastUpdate)
        {
            TimeManager time;
            const Clock::time_point start = Start(time);

            time.Update(start + 16ms);

            Assert::AreEqual(0.016f, time.GetDeltaTime(), 0.0001f);
        }

        TEST_METHOD(LongStallIsCappedSoCarsDoNotJumpThroughWalls)
        {
            TimeManager time;
            const Clock::time_point start = Start(time);

            // ウィンドウを掴んで2秒止まっていた
            time.Update(start + 2s);

            Assert::AreEqual(TimeManager::MAX_DELTA_TIME, time.GetDeltaTime());
        }

        TEST_METHOD(ClockGoingBackwardGivesZeroNotNegative)
        {
            TimeManager time;
            const Clock::time_point start = Start(time);

            time.Update(start - 5ms);

            Assert::AreEqual(0.0f, time.GetDeltaTime());
        }

        TEST_METHOD(EachUpdateMeasuresFromThePreviousOne)
        {
            TimeManager time;
            const Clock::time_point start = Start(time);

            time.Update(start + 2s);  // 止まった分は上限で切る
            time.Update(start + 2s + 10ms); // 次のフレームは、止まった後からの 10ms だけ

            Assert::AreEqual(0.010f, time.GetDeltaTime(), 0.0001f);
        }
    };

    TEST_CLASS(TargetFpsTests)
    {
    public:
        TEST_METHOD(ZeroOrBelowMeansUnlimited)
        {
            TimeManager time;
            time.SetTargetFps(-1.0f);
            Assert::AreEqual(0.0f, time.GetTargetFps());
        }

        TEST_METHOD(TargetIsKeptInsideTheSliderRange)
        {
            TimeManager time;

            time.SetTargetFps(5.0f);
            Assert::AreEqual(TimeManager::MIN_TARGET_FPS, time.GetTargetFps());

            time.SetTargetFps(1000.0f);
            Assert::AreEqual(TimeManager::MAX_TARGET_FPS, time.GetTargetFps());
        }
    };
}
