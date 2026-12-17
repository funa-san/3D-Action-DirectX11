/**
 * @file CarPhysicsTests.cpp
 * @brief 車の物理（CarPhysics）のテスト
 * @details
 * 自車と、他車のデッドレコニングが同じ Step を使う。ここが変わると、操作感と通信の両方が変わる。
 * 向きの決まり：yaw が 0 の時、車の前は -Z、左は +X（モデルが後ろ向きに作られているため）
 */
#include <CppUnitTest.h>

#include "Support/CarTestData.h"
#include "ItemRules.h"
#include "NetworkPacket.h"

#include <DirectXMath.h>
#include <algorithm>
#include <cmath>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace CarPhysicsTests
{
    constexpr float STEP = FixedStepTimer::STEP_SEC;

    const CarPhysicsParams PARAMS = CarTestData::MakeParams();

    /// @brief 前（-Z）へ走っている車
    CarPhysicsState MovingForward(float speed)
    {
        CarPhysicsState state;
        state.velZ = -speed;
        return state;
    }

    float SpeedOf(const CarPhysicsState& state) { return std::hypot(state.velX, state.velZ); }

    TEST_CLASS(DrivingTests)
    {
    public:
        TEST_METHOD(ThrottleMovesTheCarTowardItsFront)
        {
            const CarPhysicsState state = CarTestData::Run(PARAMS, {}, { .accel = 1.0f }, true, 60);

            Assert::IsTrue(state.posZ < -100.0f, L"yaw 0 の前は -Z");
            Assert::AreEqual(0.0f, state.posX, 0.01f);
            Assert::IsTrue(state.forwardSpeed > 0.0f, L"前進は正");
        }

        TEST_METHOD(PositiveTurnGoesLeft)
        {
            const CarPhysicsState state = CarTestData::Run(PARAMS, MovingForward(40.0f), { .accel = 1.0f, .turn = 1.0f }, true, 60);

            Assert::IsTrue(state.posX > 10.0f, L"前が -Z なので、左は +X");
        }

        TEST_METHOD(SteeringIsReversedWhenBackingUp)
        {
            const CarInputState left = { .turn = 1.0f };
            const CarPhysicsState forward = CarPhysics::Step(PARAMS, MovingForward(20.0f), left, true, STEP);
            const CarPhysicsState backward = CarPhysics::Step(PARAMS, MovingForward(-20.0f), left, true, STEP);

            Assert::IsTrue(forward.yawDeg < 0.0f);
            Assert::IsTrue(backward.yawDeg > 0.0f);
        }

        TEST_METHOD(StoppedCarCannotTurn)
        {
            const CarPhysicsState state = CarTestData::Run(PARAMS, {}, { .turn = 1.0f }, true, 60);

            Assert::AreEqual(0.0f, state.yawDeg);
        }

        TEST_METHOD(HandbrakeKeepsMoreSideSlip)
        {
            // 慣性ドリフトになる手前の、小さな横滑りで比べる
            CarPhysicsState sliding = MovingForward(40.0f);
            sliding.velX = CarPhysics::SLIDE_THRESHOLD * 0.5f;

            const CarPhysicsState grip = CarPhysics::Step(PARAMS, sliding, {}, true, STEP);
            const CarPhysicsState slide = CarPhysics::Step(PARAMS, sliding, { .handbrake = true }, true, STEP);

            Assert::IsTrue(std::abs(slide.velX) > std::abs(grip.velX));
        }

        TEST_METHOD(HandbrakeSlowsTheCar)
        {
            const CarPhysicsState start = MovingForward(50.0f);

            const float rolling = SpeedOf(CarTestData::Run(PARAMS, start, { .accel = 1.0f }, true, 30));
            const float braking = SpeedOf(CarTestData::Run(PARAMS, start, { .accel = 1.0f, .handbrake = true }, true, 30));

            Assert::IsTrue(braking < rolling, L"引いたら遅くなる");
            Assert::IsTrue(braking > rolling * 0.8f, L"落としすぎると、ドリフトしない方が速くなる");
        }

        TEST_METHOD(DirtIsSlowerThanRoad)
        {
            const CarInputState gas = { .accel = 1.0f };

            const float road = SpeedOf(CarTestData::Run(PARAMS, {}, gas, true, 300));
            const float dirt = SpeedOf(CarTestData::Run(PARAMS, {}, gas, false, 300));

            Assert::IsTrue(dirt < road * 0.5f);
        }
    };

    TEST_CLASS(SpeedLimitTests)
    {
    public:
        TEST_METHOD(CarNeverExceedsTopSpeed)
        {
            CarPhysicsState state;
            for (int i = 0; i < 600; ++i)
            {
                state = CarTestData::Run(PARAMS, state, { .accel = 1.0f }, true, 1);
                Assert::IsTrue(SpeedOf(state) <= PARAMS.maxSpeed);
            }
        }

        TEST_METHOD(BoostIsFasterButStaysUnderItsOwnLimit)
        {
            CarPhysicsState state;
            float fastest = 0.0f;
            for (int i = 0; i < 600; ++i)
            {
                state = CarTestData::Run(PARAMS, state, { .accel = 1.0f, .boost = true }, true, 1);
                fastest = (std::max)(fastest, SpeedOf(state));
            }

            Assert::IsTrue(fastest > PARAMS.maxSpeed);
            Assert::IsTrue(fastest <= PARAMS.maxSpeed * BOOST_MAX_SPEED_SCALE);
        }
    };

    TEST_CLASS(SpinTests)
    {
    public:
        TEST_METHOD(SpinIgnoresThrottleSteeringAndBoost)
        {
            const CarPhysicsState start = MovingForward(40.0f);

            const CarPhysicsState handsOff = CarTestData::Run(PARAMS, start, { .spin = true }, true, 30);
            const CarPhysicsState fighting = CarTestData::Run(PARAMS, start, { .accel = 1.0f, .turn = 1.0f, .boost = true, .spin = true }, true, 30);

            Assert::AreEqual(handsOff.posX, fighting.posX);
            Assert::AreEqual(handsOff.posZ, fighting.posZ);
            Assert::AreEqual(handsOff.yawDeg, fighting.yawDeg);
        }

        TEST_METHOD(SpinTurnsTheCarAndAlmostStopsIt)
        {
            const CarPhysicsState state = CarTestData::Run(PARAMS, MovingForward(40.0f), { .spin = true }, true, 30);

            Assert::AreEqual(OIL_SPIN_DEG_PER_SEC * 0.5f, state.yawDeg, 0.1f);
            Assert::IsTrue(SpeedOf(state) < 4.0f);
        }
    };

    TEST_CLASS(RepeatabilityTests)
    {
    public:
        // 同じ操作なら同じ結果、がデッドレコニングの前提。式の中に時計や乱数が入ったら、ここで気付く
        TEST_METHOD(SameInputGivesExactlyTheSameResult)
        {
            const CarInputState drift = { .accel = 1.0f, .turn = 1.0f, .handbrake = true };

            const CarPhysicsState a = CarTestData::Run(PARAMS, MovingForward(50.0f), drift, true, 300);
            const CarPhysicsState b = CarTestData::Run(PARAMS, MovingForward(50.0f), drift, true, 300);

            Assert::AreEqual(a.posX, b.posX);
            Assert::AreEqual(a.posZ, b.posZ);
            Assert::AreEqual(a.yawDeg, b.yawDeg);
            Assert::AreEqual(a.velX, b.velX);
            Assert::AreEqual(a.velZ, b.velZ);
        }

        // 先読みの最後は半端な長さのステップになる。減速の量が、刻み方で変わらないこと
        TEST_METHOD(TwoHalfStepsSlowTheCarAsMuchAsOneFullStep)
        {
            const CarPhysicsState start = MovingForward(50.0f);

            const CarPhysicsState full = CarPhysics::Step(PARAMS, start, {}, true, STEP);
            CarPhysicsState half = CarPhysics::Step(PARAMS, start, {}, true, STEP * 0.5f);
            half = CarPhysics::Step(PARAMS, half, {}, true, STEP * 0.5f);

            Assert::AreEqual(full.velZ, half.velZ, 0.001f);
        }
    };

    // 物理の式を Shared に移した時、sin・cos を DirectXMath（多項式で近づける計算）から標準ライブラリに変えた。
    // サーバー（Linux でも動く）と同じ式で確かめるため。変えたことで、操作感が変わっていないことを確かめる
    TEST_CLASS(SinCosChangeTests)
    {
    public:
        /// @brief 以前の sin・cos の求め方
        struct DirectXSinCos
        {
            void operator()(float radians, float& s, float& c) const { DirectX::XMScalarSinCos(&s, &c, radians); }
        };

        /// @brief 標準と以前の求め方で同じ操作を続け、位置のずれの最大を返す
        static float MaxPositionGap(const CarPhysicsState& start, const CarInputState& input, int steps)
        {
            CarPhysicsState now = start;
            CarPhysicsState before = start;
            float maxGap = 0.0f;
            for (int i = 0; i < steps; ++i)
            {
                now = CarPhysicsCore::Step(PARAMS, now, input, true, STEP);
                before = CarPhysicsCore::Step(PARAMS, before, input, true, STEP, DirectXSinCos{});
                maxGap = (std::max)(maxGap, std::hypot(now.posX - before.posX, now.posZ - before.posZ));
            }
            return maxGap;
        }

        TEST_METHOD(SinCosDifferenceIsTiny)
        {
            float maxDiff = 0.0f;
            for (int deg = -720; deg <= 720; ++deg)
            {
                const float rad = static_cast<float>(deg) * (CarPhysicsCore::PI / 180.0f);
                float s1, c1, s2, c2;
                CarPhysicsCore::StdSinCos{}(rad, s1, c1);
                DirectXSinCos{}(rad, s2, c2);
                maxDiff = (std::max)({ maxDiff, std::abs(s1 - s2), std::abs(c1 - c2) });
            }
            Assert::IsTrue(maxDiff < 1.0e-5f);
        }

        // サーバーが比べるのはパケットの間（数ステップ）。ここでのずれは、送る時の位置の目盛り（1）よりずっと小さいこと
        TEST_METHOD(GapBetweenPacketsIsFarBelowQuantization)
        {
            const CarInputState drift = { .accel = 1.0f, .turn = 1.0f, .handbrake = true };
            Assert::IsTrue(MaxPositionGap(MovingForward(50.0f), drift, 10) < CAR_POSITION_STEP * 0.01f);
        }

        // 長く走らせても、操作感が分かるほどはずれない（ドリフトし続けた 10秒で、位置の目盛り 1 未満）
        TEST_METHOD(GapAfterTenSecondsOfDriftIsBelowQuantization)
        {
            const CarInputState drift = { .accel = 1.0f, .turn = 1.0f, .handbrake = true };
            Assert::IsTrue(MaxPositionGap(MovingForward(50.0f), drift, 600) < CAR_POSITION_STEP);

            const CarInputState sweep = { .accel = 1.0f, .turn = -0.6f };
            Assert::IsTrue(MaxPositionGap({}, sweep, 600) < CAR_POSITION_STEP);
        }
    };

    TEST_CLASS(HashTests)
    {
    public:
        TEST_METHOD(SameParamsGiveTheSameHash)
        {
            Assert::AreEqual(CarPhysics::HashParams(PARAMS), CarPhysics::HashParams(CarTestData::MakeParams()));
        }

        // ハッシュに入れ忘れた性能があると、そこだけ改造した車が入室できてしまう
        TEST_METHOD(ChangingAnyParamChangesTheHash)
        {
            const uint32_t original = CarPhysics::HashParams(PARAMS);

            float CarPhysicsParams::* const members[] = {
                &CarPhysicsParams::acceleration, &CarPhysicsParams::maxSpeed, &CarPhysicsParams::turnSpeed,
                &CarPhysicsParams::normalFriction, &CarPhysicsParams::driftFriction,
                &CarPhysicsParams::handbrakeFriction, &CarPhysicsParams::driftOversteer, &CarPhysicsParams::handbrakeDrag };

            // 性能を増やしたら、この一覧と HashParams の両方に足す
            static_assert(sizeof(CarPhysicsParams) == sizeof(members) / sizeof(members[0]) * sizeof(float),
                "CarPhysicsParams changed: update this list and CarPhysics::HashParams.");

            for (float CarPhysicsParams::* member : members)
            {
                CarPhysicsParams changed = PARAMS;
                changed.*member += 0.01f;
                Assert::AreNotEqual(original, CarPhysics::HashParams(changed));
            }
        }
    };
}
