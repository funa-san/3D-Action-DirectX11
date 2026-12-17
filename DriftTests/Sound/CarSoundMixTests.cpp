/**
 * @file CarSoundMixTests.cpp
 * @brief 走行音の決め方（CarSoundMix）のテスト：いつ鳴らすか・距離による大きさ・左右
 */
#include <CppUnitTest.h>

#include "Game/Car/CarSoundMix.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace CarSoundMixTests
{
    using namespace CarSoundMix;

    TEST_CLASS(SpatialTests)
    {
    public:
        TEST_METHOD(NearCarIsFullVolumeAndFarCarIsSilent)
        {
            Assert::AreEqual(1.0f, ComputeSpatial(0, 0, 0, 0, -FULL_VOLUME_DISTANCE * 0.5f).volume, 0.001f, L"近くは自車と同じ大きさ");
            Assert::AreEqual(0.0f, ComputeSpatial(0, 0, 0, 0, -SILENT_DISTANCE).volume, 0.001f, L"遠くは聞こえない");
            Assert::AreEqual(0.0f, ComputeSpatial(0, 0, 0, 0, -SILENT_DISTANCE * 2.0f).volume, 0.001f);
        }

        TEST_METHOD(VolumeGetsSmallerWithDistance)
        {
            float last = 2.0f;
            for (float d = 500.0f; d < SILENT_DISTANCE; d += 500.0f)
            {
                const float volume = ComputeSpatial(0, 0, 0, d, 0).volume;
                Assert::IsTrue(volume <= last, L"遠いほど小さい（大きくなることは無い）");
                last = volume;
            }

            // 近い所の倍の距離なら、半分より小さい（反比例に、遠くで 0 にする絞りがかかる）
            const float atNear = ComputeSpatial(0, 0, 0, 0, -FULL_VOLUME_DISTANCE).volume;
            const float atDouble = ComputeSpatial(0, 0, 0, 0, -FULL_VOLUME_DISTANCE * 2.0f).volume;
            Assert::IsTrue(atDouble < atNear * 0.5f);
            Assert::IsTrue(atDouble > 0.4f);
        }

        // yaw 0 の車は -Z を向き、右は -X（物理と同じ向き）
        TEST_METHOD(CarOnTheRightIsHeardFromTheRight)
        {
            Assert::AreEqual(PAN_WIDTH, ComputeSpatial(0, 0, 0, -1000.0f, 0).pan, 0.001f, L"右（-X）");
            Assert::AreEqual(-PAN_WIDTH, ComputeSpatial(0, 0, 0, 1000.0f, 0).pan, 0.001f, L"左（+X）");
            Assert::AreEqual(0.0f, ComputeSpatial(0, 0, 0, 0, -1000.0f).pan, 0.001f, L"前は真ん中");
            Assert::AreEqual(0.0f, ComputeSpatial(0, 0, 0, 0, 1000.0f).pan, 0.001f, L"後ろも真ん中");
        }

        TEST_METHOD(PanFollowsTheListenersDirection)
        {
            // 90度回ると前は -X、右は +Z になる
            Assert::AreEqual(PAN_WIDTH, ComputeSpatial(0, 0, 90.0f, 0, 1000.0f).pan, 0.001f);
            Assert::AreEqual(0.0f, ComputeSpatial(0, 0, 90.0f, -1000.0f, 0).pan, 0.001f, L"前は真ん中");
        }

        TEST_METHOD(SamePlaceIsCentered)
        {
            const Spatial spatial = ComputeSpatial(100.0f, 100.0f, 30.0f, 100.0f, 100.0f);
            Assert::AreEqual(1.0f, spatial.volume, 0.001f);
            Assert::AreEqual(0.0f, spatial.pan, 0.001f);
        }
    };

    TEST_CLASS(TriggerTests)
    {
    public:
        TEST_METHOD(DriftNeedsHandbrakeTurnAndSpeed)
        {
            const CarInputState drift{ .accel = 1.0f, .turn = 1.0f, .handbrake = true };
            Assert::IsTrue(IsDrifting(30.0f, drift));
            Assert::IsTrue(IsDrifting(-30.0f, drift), L"バックでも鳴る");
            Assert::IsFalse(IsDrifting(1.0f, drift), L"遅いと鳴らない");

            CarInputState noHandbrake = drift;
            noHandbrake.handbrake = false;
            Assert::IsFalse(IsDrifting(30.0f, noHandbrake));

            CarInputState straight = drift;
            straight.turn = 0.0f;
            Assert::IsFalse(IsDrifting(30.0f, straight));
        }

        TEST_METHOD(AccelOnlyWhenPressingForward)
        {
            Assert::IsTrue(IsAccelPressed(CarInputState{ .accel = 1.0f }));
            Assert::IsFalse(IsAccelPressed(CarInputState{ .accel = 0.0f }));
            Assert::IsFalse(IsAccelPressed(CarInputState{ .accel = -1.0f }), L"バックは鳴らさない（自車と同じ）");
        }

        TEST_METHOD(FadeStaysBetweenZeroAndOne)
        {
            float volume = 0.0f;
            for (int i = 0; i < 120; ++i) volume = Fade(volume, true, ACCEL_FADE_IN_PER_SEC, ACCEL_FADE_OUT_PER_SEC, 1.0f / 60.0f);
            Assert::AreEqual(1.0f, volume);
            for (int i = 0; i < 120; ++i) volume = Fade(volume, false, ACCEL_FADE_IN_PER_SEC, ACCEL_FADE_OUT_PER_SEC, 1.0f / 60.0f);
            Assert::AreEqual(0.0f, volume);
        }

        TEST_METHOD(ForwardSpeedUsesTheCarsDirection)
        {
            Assert::AreEqual(10.0f, ForwardSpeed(0.0f, -10.0f, 0.0f), 0.001f, L"yaw 0 は -Z が前");
            Assert::AreEqual(-10.0f, ForwardSpeed(0.0f, 10.0f, 0.0f), 0.001f, L"後ろ向きに動けば負");
            Assert::AreEqual(10.0f, ForwardSpeed(-10.0f, 0.0f, 90.0f), 0.001f, L"yaw 90 は -X が前");
        }
    };
}
