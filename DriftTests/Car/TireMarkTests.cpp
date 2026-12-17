/**
 * @file TireMarkTests.cpp
 * @brief タイヤ痕（TireMarkEmitter）のテスト：ドリフト中だけ付くこと、変な所でつながらないこと
 */
#include <CppUnitTest.h>

#include "Game/Car/TireMarkEmitter.h"

#include <vector>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace TireMarkTests
{
    constexpr float WIDTH = 24.0f;

    CarPartsTransforms MakeParts()
    {
        CarPartsTransforms parts;
        parts.wheelRL.posX = 60.0f;
        parts.wheelRR.posX = -60.0f;
        return parts;
    }

    /// @brief 車の向き（yaw 0）を変えずに、決まった速度で進める
    struct Car
    {
        TireMarkEmitter emitter;
        CarMotionState motion;
        std::vector<TireMarkSegment> marks;

        Car() { motion.pose.scale = 1.0f; }

        void Run(float velX, float velZ, int frames, bool canMark = true)
        {
            motion.velocityX = velX;
            motion.velocityZ = velZ;
            for (int i = 0; i < frames; ++i)
            {
                motion.pose.posX += velX;
                motion.pose.posZ += velZ;
                emitter.Update(motion, MakeParts(), canMark, WIDTH, marks);
            }
        }
    };

    TEST_CLASS(TireMarkEmitterTests)
    {
    public:
        TEST_METHOD(DrivingStraightLeavesNoMarks)
        {
            Car car;
            car.Run(0.0f, -57.0f, 60);
            Assert::IsTrue(car.marks.empty());
        }

        TEST_METHOD(SlidingBelowTheThresholdLeavesNoMarks)
        {
            Car car;
            car.Run(4.9f, -50.0f, 60);
            Assert::IsTrue(car.marks.empty());
        }

        TEST_METHOD(DriftingLeavesMarksFromBothRearWheels)
        {
            Car car;
            car.Run(20.0f, -40.0f, 11); // 最初の1回は起点になるだけ
            Assert::AreEqual<size_t>(20, car.marks.size());
        }

        TEST_METHOD(MarksConnectWithoutGaps)
        {
            Car car;
            car.Run(20.0f, -40.0f, 10);
            for (size_t i = 2; i < car.marks.size(); ++i) // 左右が交互に並ぶ
            {
                Assert::AreEqual(car.marks[i - 2].toLeft.x, car.marks[i].fromLeft.x);
                Assert::AreEqual(car.marks[i - 2].toRight.z, car.marks[i].fromRight.z);
            }
        }

        TEST_METHOD(MarksStopAndFadeOutWhenTheDriftEnds)
        {
            Car car;
            car.Run(20.0f, -40.0f, 10);
            const size_t during = car.marks.size();
            car.Run(0.0f, -50.0f, 60);
            Assert::AreEqual(during + 2, car.marks.size()); // 薄く消える区切りを左右1つずつ付けて終わる
            Assert::AreEqual(0.0f, car.marks.back().toStrength);
        }

        TEST_METHOD(NextDriftDoesNotConnectToThePreviousOne)
        {
            Car car;
            car.Run(20.0f, -40.0f, 10);
            car.Run(0.0f, -50.0f, 60);
            const size_t before = car.marks.size();
            const float endZ = car.marks.back().toLeft.z;
            car.Run(20.0f, -40.0f, 5);
            Assert::IsTrue(car.marks.size() > before);
            Assert::IsTrue(car.marks[before].fromLeft.z < endZ - 1000.0f);
        }

        TEST_METHOD(StoppingAfterADriftDoesNotKeepMarking)
        {
            Car car;
            car.Run(20.0f, -40.0f, 10);
            const size_t during = car.marks.size();
            car.Run(0.0f, 0.0f, 60);
            car.Run(0.0f, -50.0f, 60);
            Assert::AreEqual(during + 2, car.marks.size());
        }

        TEST_METHOD(TeleportDoesNotDrawALineAcrossTheCourse)
        {
            Car car;
            car.Run(20.0f, -40.0f, 10);
            const size_t before = car.marks.size();
            car.motion.pose.posX += 5000.0f;
            car.Run(20.0f, -40.0f, 1);
            Assert::AreEqual(before, car.marks.size());
        }

        TEST_METHOD(OffRoadLeavesNoMarks)
        {
            Car car;
            car.Run(20.0f, -40.0f, 60, false);
            Assert::IsTrue(car.marks.empty());
        }
    };
}
