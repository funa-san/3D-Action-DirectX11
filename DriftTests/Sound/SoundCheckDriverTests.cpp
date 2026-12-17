/**
 * @file SoundCheckDriverTests.cpp
 * @brief 音の同期を確かめる時の bot の運転のテスト：決まったリズムで音が鳴り、その場から離れていかない
 */
#include <CppUnitTest.h>

#include "Game/Bot/SoundCheckDriver.h"
#include "Game/Car/CarSoundMix.h"

#include <algorithm>
#include <cmath>
#include <vector>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace SoundCheckDriverTests
{
    constexpr float STEP_SEC = 1.0f / 60.0f;
    constexpr int CYCLE = SoundCheckDriver::ACCEL_PERIOD_STEPS + SoundCheckDriver::DRIFT_PERIOD_STEPS;

    /// @brief 1ステップで、どの音が鳴る操作だったか
    struct Heard
    {
        bool accel = false;
        bool drift = false;
    };

    /// @brief 運転させて進める
    Heard Advance(SoundCheckDriver& driver, CarPhysicsState& car, bool isCueing)
    {
        const CarInputState input = driver.Decide(OFFICIAL_CAR_PARAMS, car, isCueing);
        car = CarPhysicsCore::Step(OFFICIAL_CAR_PARAMS, car, input, true, STEP_SEC);
        return { CarSoundMix::IsAccelPressed(input), CarSoundMix::IsDrifting(car.forwardSpeed, input) };
    }

    TEST_CLASS(RhythmTests)
    {
    public:
        TEST_METHOD(EachCycleHasTwoAccelSoundsAndOneDrift)
        {
            SoundCheckDriver driver;
            driver.Begin();
            CarPhysicsState car;

            for (int cycle = 0; cycle < 4; ++cycle)
            {
                int accelStarts = 0, driftStarts = 0;
                Heard previous;
                for (int i = 0; i < CYCLE; ++i)
                {
                    const Heard now = Advance(driver, car, true);
                    if (now.accel && !previous.accel) ++accelStarts;
                    if (now.drift && !previous.drift) ++driftStarts;
                    previous = now;
                }
                Assert::AreEqual(2, accelStarts, L"アクセル音は 2 回（アクセルの回とドリフトの回）。戻る間は鳴らない");
                Assert::AreEqual(1, driftStarts, L"ドリフト音は 1 回");
            }
        }

        TEST_METHOD(StaysNearTheSamePlaceForFiveMinutes)
        {
            SoundCheckDriver driver;
            driver.Begin();
            CarPhysicsState car;
            car.yawDeg = -90.0f; // スタート位置と同じ向き

            float farthest = 0.0f;
            for (int i = 0; i < 60 * 300; ++i)
            {
                Advance(driver, car, true);
                farthest = (std::max)(farthest, std::hypot(car.posX, car.posZ));
            }
            Assert::IsTrue(farthest < 750.0f, (L"隣のスタート位置（750 先）まで行かない。一番離れた距離: " + std::to_wstring(farthest)).c_str());
        }

        TEST_METHOD(StopsFirstWhenStartedAtTopSpeed)
        {
            SoundCheckDriver driver;
            driver.Begin();
            CarPhysicsState car;
            car.velZ = -OFFICIAL_CAR_PARAMS.maxSpeed; // 向き 0 の車の前は -Z

            // 止まるまでは音を出さず、2 秒以内に最初のアクセル音が鳴る
            int firstAccel = -1;
            for (int i = 0; i < 120 && firstAccel < 0; ++i)
            {
                const float speedBefore = std::hypot(car.velX, car.velZ);
                if (!Advance(driver, car, true).accel) continue;
                firstAccel = i;
                Assert::IsTrue(speedBefore < 1.5f, L"止まってから踏む");
            }
            Assert::IsTrue(firstAccel > 0, L"2 秒以内に始まる");
        }

        TEST_METHOD(SilentBotStaysSilentAndStill)
        {
            SoundCheckDriver driver;
            driver.Begin();
            CarPhysicsState car;
            for (int i = 0; i < CYCLE * 2; ++i)
            {
                const Heard now = Advance(driver, car, false);
                Assert::IsFalse(now.accel || now.drift);
            }
            Assert::IsTrue(std::hypot(car.posX, car.posZ) < 1.0f);
        }
    };
}
