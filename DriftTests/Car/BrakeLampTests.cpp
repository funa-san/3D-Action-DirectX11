/**
 * @file BrakeLampTests.cpp
 * @brief ブレーキランプ（BrakeLamp）のテスト：点くタイミングと、光る場所
 */
#include <CppUnitTest.h>

#include "Game/Car/BrakeLamp.h"

#include <vector>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace BrakeLampTests
{
    constexpr float FRAME = 1.0f / 60.0f;

    /// @brief 原点にいる向き 0 の車（後ろは +z）を、cameraZ から見た時の光
    std::vector<GlowQuad> Emit(const BrakeLamp& lamp, float cameraZ, float bodyOffsetY = 0.0f)
    {
        TransformData pose;
        pose.scale = 1.0f;
        std::vector<GlowQuad> quads;
        lamp.Emit(pose, bodyOffsetY, { 0.0f, 100.0f, cameraZ }, 1.0f, quads);
        return quads;
    }

    TEST_CLASS(BrakeLampTest)
    {
    public:
        TEST_METHOD(LightsAtOnceAndFadesAfterRelease)
        {
            BrakeLamp lamp;
            lamp.Update(FRAME, true);
            Assert::AreEqual(1.0f, lamp.GetBrightness());

            lamp.Update(FRAME, false);
            Assert::IsTrue(lamp.GetBrightness() > 0.0f && lamp.GetBrightness() < 1.0f);

            lamp.Update(BrakeLamp::FADE_OUT_SEC, false);
            Assert::AreEqual(0.0f, lamp.GetBrightness());
        }

        TEST_METHOD(DarkWhenHandbrakeIsNotPulled)
        {
            BrakeLamp lamp;
            lamp.Update(FRAME, false);
            Assert::IsTrue(Emit(lamp, 600.0f).empty());
        }

        TEST_METHOD(SeenOnlyFromBehind)
        {
            BrakeLamp lamp;
            lamp.Update(FRAME, true);
            Assert::IsFalse(Emit(lamp, 600.0f).empty());
            Assert::IsTrue(Emit(lamp, -600.0f).empty());
        }

        TEST_METHOD(LeftAndRightMatchAndMoveWithBody)
        {
            BrakeLamp lamp;
            lamp.Update(FRAME, true);
            const std::vector<GlowQuad> low = Emit(lamp, 600.0f);
            const std::vector<GlowQuad> high = Emit(lamp, 600.0f, 5.0f);

            float sumX = 0.0f;
            for (size_t i = 0; i < low.size(); ++i)
            {
                sumX += low[i].center.x;
                Assert::AreEqual(low[i].center.y + 5.0f, high[i].center.y, 0.001f);
            }
            Assert::AreEqual(0.0f, sumX, 0.001f);
        }
    };
}
