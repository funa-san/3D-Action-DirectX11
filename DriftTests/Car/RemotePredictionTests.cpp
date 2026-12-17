/**
 * @file RemotePredictionTests.cpp
 * @brief 他車のデッドレコニング（RemotePrediction）のテスト
 * @details
 * 「持ち主の PC で実際に走った結果」を CarPhysics で作り、受け手の先読みと比べる。
 * 通信も画面も使わないので、遅れの長さや操作を自由に決めて確かめられる
 */
#include <CppUnitTest.h>

#include "Support/CarTestData.h"
#include "Domain/Car/RemotePrediction.h"
#include "Engine/Utility/MathUtility.h"

#include <cmath>
#include <string>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;
using namespace RemotePrediction;

namespace RemotePredictionTests
{
    const CarPhysicsParams PARAMS = CarTestData::MakeParams();

    constexpr int DELAY_STEPS = 12; ///< 届くまでの遅れ（12ステップ = 200ms）
    constexpr float DELAY_SEC = DELAY_STEPS * FixedStepTimer::STEP_SEC;

    constexpr Mode ALL_MODES[] = { Mode::Linear, Mode::ArcCourse, Mode::Physics, Mode::None };

    /// @brief 前（-Z）へ走っている車
    CarPhysicsState MovingForward(float speed)
    {
        CarPhysicsState state;
        state.velZ = -speed;
        return state;
    }

    /// @brief 持ち主の状態を、受け手に届く形にする（速度は秒速に直る）
    RemoteMotion ToMotion(const CarPhysicsState& state, const CarInputState& input, bool isOnRoad = true)
    {
        RemoteMotion motion;
        motion.posX = state.posX;
        motion.posZ = state.posZ;
        motion.yawDeg = state.yawDeg;
        motion.velX = state.velX * FRAMES_PER_SEC;
        motion.velZ = state.velZ * FRAMES_PER_SEC;
        motion.input = input;
        motion.isOnRoad = isOnRoad;
        return motion;
    }

    /// @brief 先読みした位置と、実際の位置のずれ
    float ErrorOf(const RemoteMotion& predicted, const CarPhysicsState& actual)
    {
        return std::hypot(predicted.posX - actual.posX, predicted.posZ - actual.posZ);
    }

    float SpeedOf(const RemoteMotion& motion) { return std::hypot(motion.velX, motion.velZ); }

    TEST_CLASS(PhysicsPredictionTests)
    {
    public:
        // この方式の一番の約束：操作が変わらなければ、遅れていても持ち主と同じ場所に見える
        TEST_METHOD(MatchesTheOwnerWhileTheInputContinues)
        {
            struct Case { const wchar_t* name; CarInputState input; bool isOnRoad; };
            const Case cases[] = {
                { L"straight", { .accel = 1.0f }, true },
                { L"coast",    { }, true },
                { L"turn",     { .accel = 1.0f, .turn = 1.0f }, true },
                { L"drift",    { .accel = 1.0f, .turn = -1.0f, .handbrake = true }, true },
                { L"boost",    { .accel = 1.0f, .boost = true }, true },
                { L"spin",     { .spin = true }, true },
                { L"dirt",     { .accel = 1.0f, .turn = 1.0f }, false },
            };

            for (const Case& c : cases)
            {
                const CarPhysicsState sent = CarTestData::Run(PARAMS, MovingForward(45.0f), c.input, c.isOnRoad, 20);
                const CarPhysicsState actual = CarTestData::Run(PARAMS, sent, c.input, c.isOnRoad, DELAY_STEPS);

                const RemoteMotion predicted = PredictPhysics(ToMotion(sent, c.input, c.isOnRoad), DELAY_SEC, PARAMS);

                // 車の長さは約 280
                Assert::IsTrue(ErrorOf(predicted, actual) < 0.5f, c.name);
                Assert::AreEqual(0.0f, MathUtility::ShortestAngleDeltaDeg(actual.yawDeg, predicted.yawDeg), 0.05f, c.name);
                Assert::AreEqual(actual.velX * FRAMES_PER_SEC, predicted.velX, 1.0f, c.name);
                Assert::AreEqual(actual.velZ * FRAMES_PER_SEC, predicted.velZ, 1.0f, c.name);
            }
        }

        // この方式の限界：操作が変わると外れる。次の状態が届けば、また合う
        TEST_METHOD(MissesWhenTheInputChangesUntilTheNextStateArrives)
        {
            const CarInputState straight = { .accel = 1.0f };
            const CarInputState braking = { .accel = -1.0f, .turn = 1.0f };
            const CarPhysicsState sent = MovingForward(50.0f);

            // 送った直後に、ブレーキを踏んで曲がった
            const CarPhysicsState mid = CarTestData::Run(PARAMS, sent, braking, true, DELAY_STEPS / 2);
            const CarPhysicsState actual = CarTestData::Run(PARAMS, mid, braking, true, DELAY_STEPS / 2);

            const float missed = ErrorOf(PredictPhysics(ToMotion(sent, straight), DELAY_SEC, PARAMS), actual);
            const float corrected = ErrorOf(PredictPhysics(ToMotion(mid, braking), DELAY_SEC * 0.5f, PARAMS), actual);

            Assert::IsTrue(missed > 50.0f);
            Assert::IsTrue(corrected < 0.5f);
        }

        // 入室の時に車の性能のハッシュを比べる理由
        TEST_METHOD(MissesWhenTheOwnerHasDifferentCarSettings)
        {
            CarPhysicsParams tuned = PARAMS;
            tuned.acceleration *= 2.0f;

            const CarInputState gas = { .accel = 1.0f };
            const CarPhysicsState sent = MovingForward(20.0f);
            const CarPhysicsState actual = CarTestData::Run(tuned, sent, gas, true, DELAY_STEPS);

            Assert::IsTrue(ErrorOf(PredictPhysics(ToMotion(sent, gas), DELAY_SEC, PARAMS), actual) > 50.0f);
        }
    };

    TEST_CLASS(TimeTests)
    {
    public:
        TEST_METHOD(ZeroAgeKeepsTheArrivedState)
        {
            const RemoteMotion last = ToMotion(MovingForward(50.0f), { .accel = 1.0f, .turn = 1.0f });

            for (const Mode mode : ALL_MODES)
            {
                const RemoteMotion predicted = Predict(mode, last, 0.0f, PARAMS);
                Assert::AreEqual(last.posX, predicted.posX, 0.001f);
                Assert::AreEqual(last.posZ, predicted.posZ, 0.001f);
                Assert::AreEqual(last.velZ, predicted.velZ, 0.01f);
            }
        }

        TEST_METHOD(NoneModeNeverMoves)
        {
            const RemoteMotion last = ToMotion(MovingForward(50.0f), { .accel = 1.0f });
            const RemoteMotion predicted = Predict(Mode::None, last, 0.2f, PARAMS);

            Assert::AreEqual(last.posZ, predicted.posZ);
        }

        // 当たり判定は、届いた時刻より少し前の位置も聞く
        TEST_METHOD(NegativeAgeGoesBack)
        {
            const RemoteMotion last = ToMotion(MovingForward(50.0f), {});

            for (const Mode mode : { Mode::Linear, Mode::ArcCourse, Mode::Physics })
            {
                // 前（-Z）へ走っているので、過去は +Z 側
                Assert::AreEqual(30.0f, Predict(mode, last, -0.01f, PARAMS).posZ, 0.1f);
            }
        }

        // 物理のステップの境目や、先読みの上限をまたぐ所で、車が飛んで見えないこと
        TEST_METHOD(PositionNeverJumpsAsTimeGoesOn)
        {
            const CarInputState drift = { .accel = 1.0f, .turn = 1.0f, .handbrake = true };
            RemoteMotion last = ToMotion(MovingForward(50.0f), drift);
            last.courseRateDeg = 60.0f;

            // 1ms に進める距離の上限（最高速は 1ms で約 3.5）
            const float limit = PARAMS.maxSpeed * FRAMES_PER_SEC * 0.001f * 1.1f;

            for (const Mode mode : ALL_MODES)
            {
                RemoteMotion prev = Predict(mode, last, 0.0f, PARAMS);
                for (int ms = 1; ms <= 1000; ++ms)
                {
                    const RemoteMotion now = Predict(mode, last, static_cast<float>(ms) / 1000.0f, PARAMS);
                    Assert::IsTrue(std::hypot(now.posX - prev.posX, now.posZ - prev.posZ) <= limit,
                        (L"jumped at " + std::to_wstring(ms) + L" ms").c_str());
                    prev = now;
                }
            }
        }

        // 回線が切れた車を、壁の向こうまで走らせ続けない
        TEST_METHOD(CarGlidesToAStopWhenNothingArrives)
        {
            const RemoteMotion last = ToMotion(MovingForward(50.0f), { .accel = 1.0f });
            const float farthest = PARAMS.maxSpeed * FRAMES_PER_SEC * (MAX_PREDICT_SEC + GLIDE_SEC);

            for (const Mode mode : { Mode::Linear, Mode::ArcCourse, Mode::Physics })
            {
                const RemoteMotion after3 = Predict(mode, last, 3.0f, PARAMS);
                const RemoteMotion after10 = Predict(mode, last, 10.0f, PARAMS);

                Assert::IsTrue(std::abs(after10.posZ) <= farthest);
                Assert::AreEqual(after3.posZ, after10.posZ, 0.1f);
                Assert::IsTrue(SpeedOf(after10) < 1.0f);
            }
        }
    };

    TEST_CLASS(ArcTests)
    {
    public:
        TEST_METHOD(NoTurnIsTheSameAsLinear)
        {
            const RemoteMotion last = ToMotion(MovingForward(50.0f), {});

            const RemoteMotion arc = PredictArc(last, 0.2f, 0.0f);
            const RemoteMotion linear = PredictLinear(last, 0.2f);

            Assert::AreEqual(linear.posX, arc.posX, 0.01f);
            Assert::AreEqual(linear.posZ, arc.posZ, 0.01f);
        }

        TEST_METHOD(QuarterTurnFollowsACircle)
        {
            // +Z へ秒速 1000 で走り、0.3 秒で 90 度曲がる。半径 = 速さ ÷ 回る速さ（ラジアン）
            RemoteMotion last;
            last.velZ = 1000.0f;
            const float radius = 1000.0f / DirectX::XMConvertToRadians(300.0f);

            const RemoteMotion arc = PredictArc(last, 0.3f, 300.0f);

            Assert::AreEqual(radius, arc.posX, 0.1f);
            Assert::AreEqual(radius, arc.posZ, 0.1f);
            Assert::AreEqual(1000.0f, arc.velX, 0.1f);
            Assert::AreEqual(0.0f, arc.velZ, 0.1f);
        }
    };

    TEST_CLASS(RateTests)
    {
    public:
        TEST_METHOD(YawRateTakesTheShortWayAcrossZero)
        {
            // 359 度から 1 度は「+2 度」。-358 度と間違えると、車が逆に1回転して見える
            Assert::AreEqual(20.0f, EstimateYawRateDeg(359.0f, 1.0f, 100), 0.01f);
            Assert::AreEqual(-20.0f, EstimateYawRateDeg(1.0f, 359.0f, 100), 0.01f);
        }

        TEST_METHOD(YawRateIsCapped)
        {
            Assert::AreEqual(MAX_YAW_RATE_DEG, EstimateYawRateDeg(0.0f, 170.0f, 10));
            Assert::AreEqual(-MAX_YAW_RATE_DEG, EstimateYawRateDeg(170.0f, 0.0f, 10));
        }

        TEST_METHOD(RateIsZeroWhenTheIntervalIsUnusable)
        {
            Assert::IsFalse(IsRateIntervalValid(MIN_RATE_SAMPLE_MS - 1));
            Assert::IsTrue(IsRateIntervalValid(MIN_RATE_SAMPLE_MS));
            Assert::IsTrue(IsRateIntervalValid(MAX_RATE_SAMPLE_MS));
            Assert::IsFalse(IsRateIntervalValid(MAX_RATE_SAMPLE_MS + 1));

            Assert::AreEqual(0.0f, EstimateYawRateDeg(0.0f, 10.0f, 0)); // 0 で割らない
        }

        TEST_METHOD(CourseRateMeasuresTheDirectionOfTravelNotTheCar)
        {
            // 車の向きは同じまま、進む向きだけ +Z から 45 度変わった（ドリフト中）
            RemoteMotion prev, next;
            prev.velZ = 1000.0f;
            next.velX = 1000.0f;
            next.velZ = 1000.0f;

            Assert::AreEqual(450.0f, EstimateCourseRateDeg(prev, next, 100), 0.1f);
        }

        TEST_METHOD(CourseRateIsZeroWhenTooSlow)
        {
            RemoteMotion prev, next;
            prev.velZ = MIN_COURSE_SPEED * 0.5f;
            next.velX = MIN_COURSE_SPEED * 0.5f;

            Assert::AreEqual(0.0f, EstimateCourseRateDeg(prev, next, 100));
        }
    };
}
