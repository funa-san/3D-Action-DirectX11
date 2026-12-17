/**
 * @file NameTagHudTests.cpp
 * @brief 他車の札の位置（NameTagHud::ProjectToHud）と大きさ（ScaleForDistance）のテスト
 */
#include <CppUnitTest.h>

#include "Game/UI/NameTagHud.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;
using namespace DirectX;

namespace NameTagHudTests
{
    /// @brief 原点から +Z を向いたカメラ（ゲームと同じ左手系・1280x720）
    XMMATRIX MakeViewProj()
    {
        const XMMATRIX view = XMMatrixLookAtLH(XMVectorSet(0.0f, 0.0f, 0.0f, 1.0f), XMVectorSet(0.0f, 0.0f, 1.0f, 1.0f), XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f));
        const XMMATRIX proj = XMMatrixPerspectiveFovLH(XMConvertToRadians(60.0f), 1280.0f / 720.0f, 1.0f, 10000.0f);
        return view * proj;
    }

    TEST_CLASS(NameTagHudTest)
    {
    public:
        TEST_METHOD(PointStraightAheadIsAtTheScreenCenter)
        {
            const std::optional<XMFLOAT2> pos = NameTagHud::ProjectToHud({ 0.0f, 0.0f, 500.0f }, MakeViewProj());
            Assert::IsTrue(pos.has_value());
            Assert::AreEqual(640.0f, pos->x, 0.01f);
            Assert::AreEqual(360.0f, pos->y, 0.01f);
        }

        TEST_METHOD(HigherPointIsHigherOnTheScreen)
        {
            // 画面の y は下向き。上にある物ほど y が小さい
            const std::optional<XMFLOAT2> low = NameTagHud::ProjectToHud({ 0.0f, 0.0f, 500.0f }, MakeViewProj());
            const std::optional<XMFLOAT2> high = NameTagHud::ProjectToHud({ 0.0f, 100.0f, 500.0f }, MakeViewProj());
            Assert::IsTrue(low.has_value() && high.has_value());
            Assert::IsTrue(high->y < low->y);
        }

        TEST_METHOD(PointBehindTheCameraHasNoTag)
        {
            Assert::IsFalse(NameTagHud::ProjectToHud({ 0.0f, 0.0f, -500.0f }, MakeViewProj()).has_value());
        }

        TEST_METHOD(PointFarOutsideTheScreenHasNoTag)
        {
            Assert::IsFalse(NameTagHud::ProjectToHud({ 5000.0f, 0.0f, 500.0f }, MakeViewProj()).has_value());
        }

        TEST_METHOD(FartherCarsGetSmallerTagsDownToTheMinimum)
        {
            Assert::AreEqual(1.0f, NameTagHud::ScaleForDistance(100.0f), L"近い車はいちばん大きい");
            Assert::IsTrue(NameTagHud::ScaleForDistance(900.0f) < 1.0f);
            Assert::AreEqual(NameTagHud::MIN_SCALE, NameTagHud::ScaleForDistance(100000.0f), L"とても遠くても下限より小さくしない");
        }
    };
}
