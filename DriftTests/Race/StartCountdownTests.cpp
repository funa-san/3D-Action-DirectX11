/**
 * @file StartCountdownTests.cpp
 * @brief レースのスタート（導入 → 3,2,1 → GO!! → レース）のテスト（StartCountdown に偽物の時計と通信を渡す）
 * @details 時計は FakeClock なので、待たずに「GO の何秒前」の場面を作れる
 */
#include <CppUnitTest.h>

#include "Support/FakeClock.h"
#include "Support/FakeRaceNetwork.h"
#include "Game/Race/StartCountdown.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace Microsoft::VisualStudio::CppUnitTestFramework
{
    template <> inline std::wstring ToString<RaceState>(const RaceState& state)
    {
        return std::to_wstring(static_cast<int>(state));
    }
}

namespace StartCountdownTests
{
    constexpr float START_TIMER = 2.99f; ///< RaceManager の最初のタイマー

    TEST_CLASS(SoloTests)
    {
    public:
        TEST_METHOD(GoIsDecidedOnTheFirstFrame)
        {
            FakeClock clock;
            FakeRaceNetwork network;
            StartCountdown countdown;
            countdown.Init(network, clock);

            const StartCountdownStep step = countdown.Update(RaceState::WaitSync, START_TIMER);

            Assert::IsTrue(step.hasGoTime, L"ソロはサーバーを待たない");
            Assert::IsTrue(step.goResolvedMs.has_value(), L"最初のフレームで GO の時刻が決まる");
            Assert::AreEqual(clock.nowMs + StartCountdown::OFFLINE_START_DELAY_MS, *step.goResolvedMs,
                L"GO は今から決まった時間後（導入3秒 + 3,2,1 の3秒）");
            Assert::AreEqual(RaceState::WaitSync, step.phase, L"始めは導入の演出");
        }

        TEST_METHOD(GoIsDecidedOnlyOnce)
        {
            FakeClock clock;
            FakeRaceNetwork network;
            StartCountdown countdown;
            countdown.Init(network, clock);

            const uint32_t goMs = *countdown.Update(RaceState::WaitSync, START_TIMER).goResolvedMs;
            clock.nowMs += 500;
            const StartCountdownStep second = countdown.Update(RaceState::WaitSync, START_TIMER);

            Assert::IsFalse(second.goResolvedMs.has_value(), L"2回目からは決め直さない");
            Assert::AreEqual(goMs, *countdown.GetGoLocalTime(), L"GO の時刻は動かない");
        }

        TEST_METHOD(PhasesFollowTheClock)
        {
            FakeClock clock;
            FakeRaceNetwork network;
            StartCountdown countdown;
            countdown.Init(network, clock);
            const uint32_t goMs = *countdown.Update(RaceState::WaitSync, START_TIMER).goResolvedMs;

            clock.nowMs = goMs - 3500;
            Assert::AreEqual(RaceState::WaitSync, countdown.Update(RaceState::WaitSync, START_TIMER).phase, L"GO の 3.5 秒前はまだ導入");

            clock.nowMs = goMs - 2500;
            const StartCountdownStep countdownStep = countdown.Update(RaceState::WaitSync, START_TIMER);
            Assert::AreEqual(RaceState::Countdown, countdownStep.phase, L"GO の 3 秒前から 3,2,1");
            Assert::AreEqual(2.5f, countdownStep.timer, L"タイマーは GO までの秒数");

            clock.nowMs = goMs;
            Assert::AreEqual(RaceState::Go, countdown.Update(RaceState::Countdown, 0.1f).phase, L"GO の時刻ちょうどで GO!!");

            clock.nowMs = goMs + 500;
            Assert::AreEqual(RaceState::Go, countdown.Update(RaceState::Go, 0.0f).phase, L"GO!! は 1 秒出す");

            clock.nowMs = goMs + 1000;
            Assert::AreEqual(RaceState::Racing, countdown.Update(RaceState::Go, -0.5f).phase, L"1 秒たったらレース");
        }

        TEST_METHOD(TimerNeverShowsMoreThanThree)
        {
            FakeClock clock;
            FakeRaceNetwork network;
            StartCountdown countdown;
            countdown.Init(network, clock);

            const StartCountdownStep step = countdown.Update(RaceState::WaitSync, START_TIMER);
            Assert::AreEqual(StartCountdown::COUNTDOWN_SEC - 0.01f, step.timer, L"導入の間も、タイマーは 2.99 より大きくしない");
        }
    };

    TEST_CLASS(BeepTests)
    {
    public:
        /// @brief ソロで GO の時刻を決め、GO の何ミリ秒前かに時計を合わせる
        static uint32_t StartSolo(FakeClock& clock, FakeRaceNetwork& network, StartCountdown& countdown)
        {
            countdown.Init(network, clock);
            return *countdown.Update(RaceState::WaitSync, START_TIMER).goResolvedMs;
        }

        TEST_METHOD(BeepsWhenTheSecondChanges)
        {
            FakeClock clock;
            FakeRaceNetwork network;
            StartCountdown countdown;
            const uint32_t goMs = StartSolo(clock, network, countdown);

            clock.nowMs = goMs - 1900; // 2.5 秒前 → 1.9 秒前で、表示の秒が 2 から 1 に変わる
            Assert::IsTrue(countdown.Update(RaceState::Countdown, 2.5f).shouldBeep, L"秒が変わったら鳴らす");
        }

        TEST_METHOD(NoBeepWithinTheSameSecond)
        {
            FakeClock clock;
            FakeRaceNetwork network;
            StartCountdown countdown;
            const uint32_t goMs = StartSolo(clock, network, countdown);

            clock.nowMs = goMs - 2250;
            Assert::IsFalse(countdown.Update(RaceState::Countdown, 2.5f).shouldBeep, L"同じ秒の間は鳴らさない");
        }

        TEST_METHOD(NoBeepWhenThePhaseChanges)
        {
            FakeClock clock;
            FakeRaceNetwork network;
            StartCountdown countdown;
            const uint32_t goMs = StartSolo(clock, network, countdown);

            // 導入から 3,2,1 に入った時の「3」の音は、呼ぶ側が段階の切り替えで鳴らす（二重に鳴らさない）
            clock.nowMs = goMs - 2900;
            Assert::IsFalse(countdown.Update(RaceState::WaitSync, START_TIMER).shouldBeep);
        }
    };

    TEST_CLASS(OnlineTests)
    {
    public:
        TEST_METHOD(WaitsForTheServerGoTime)
        {
            FakeClock clock;
            FakeRaceNetwork network;
            network.isOnline = true;
            StartCountdown countdown;
            countdown.Init(network, clock);

            const StartCountdownStep step = countdown.Update(RaceState::WaitSync, START_TIMER);
            Assert::IsFalse(step.hasGoTime, L"全員の読み込みが終わるまで、サーバーから GO の時刻は届かない");
            Assert::AreEqual(RaceState::WaitSync, step.phase, L"届くまでは導入のまま");
            Assert::IsFalse(countdown.GetGoLocalTime().has_value());
        }

        TEST_METHOD(UsesTheServerGoTimeOnceItArrives)
        {
            FakeClock clock;
            FakeRaceNetwork network;
            network.isOnline = true;
            StartCountdown countdown;
            countdown.Init(network, clock);
            countdown.Update(RaceState::WaitSync, START_TIMER);

            network.goLocalTime = clock.nowMs + 4000;
            const StartCountdownStep step = countdown.Update(RaceState::WaitSync, START_TIMER);

            Assert::IsTrue(step.goResolvedMs.has_value());
            Assert::AreEqual(*network.goLocalTime, *step.goResolvedMs, L"GO の時刻はサーバーが決めたもの（全員が同じ瞬間に GO になる）");
        }

        TEST_METHOD(LateLoadingJumpsStraightToRacing)
        {
            FakeClock clock;
            FakeRaceNetwork network;
            network.isOnline = true;
            network.goLocalTime = clock.nowMs - 5000; // 読み込みが遅れて、GO を 5 秒過ぎていた
            StartCountdown countdown;
            countdown.Init(network, clock);

            Assert::AreEqual(RaceState::Racing, countdown.Update(RaceState::WaitSync, START_TIMER).phase,
                L"GO を過ぎていたら、3,2,1 を飛ばしてすぐ走る");
        }
    };
}
