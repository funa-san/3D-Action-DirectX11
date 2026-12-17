/**
 * @file CarInputTests.cpp
 * @brief 車の操作の戦略のテスト（PlayerInput に偽物の入力を、AIInput に決めた目標を渡す）
 * @details
 * PlayerInput は IInputDevice だけを知るので、本物のキーボードの代わりに FakeInputDevice を渡して、
 * 「どのキーでどの向きになるか」を確かめる。accel は +1 が前進、turn は +1 が左という約束もここで守る
 */
#include <CppUnitTest.h>

#include "Support/FakeInputDevice.h"
#include "Game/Car/ICarInput.h"
#include "Engine/Utility/TransformData.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace CarInputTests
{
    TEST_CLASS(PlayerInputTests)
    {
    public:
        TEST_METHOD(NothingPressedMeansNoInput)
        {
            FakeInputDevice device;
            PlayerInput input(device);

            const CarInputState state = input.GetInput(nullptr);
            Assert::AreEqual(0.0f, state.accel);
            Assert::AreEqual(0.0f, state.turn);
            Assert::IsFalse(state.handbrake);
        }

        TEST_METHOD(WGoesForwardAndSGoesBack)
        {
            FakeInputDevice device;
            PlayerInput input(device);

            device.pressedKeys = { VK_W };
            Assert::AreEqual(1.0f, input.GetInput(nullptr).accel, L"W は前進（+1）");

            device.pressedKeys = { VK_S };
            Assert::AreEqual(-1.0f, input.GetInput(nullptr).accel, L"S は後退（-1）");

            device.pressedKeys = { VK_W, VK_S };
            Assert::AreEqual(0.0f, input.GetInput(nullptr).accel, L"両方押すと打ち消し合う");
        }

        TEST_METHOD(TriggersAreAnalogAndClamped)
        {
            FakeInputDevice device;
            PlayerInput input(device);

            device.rightTrigger = 0.5f;
            Assert::AreEqual(0.5f, input.GetInput(nullptr).accel, L"右トリガーは踏んだ分だけ前進");

            device.rightTrigger = 0.0f;
            device.leftTrigger = 0.5f;
            Assert::AreEqual(-0.5f, input.GetInput(nullptr).accel, L"左トリガーは踏んだ分だけ後退");

            device.pressedKeys = { VK_W };
            device.leftTrigger = 0.0f;
            device.rightTrigger = 1.0f;
            Assert::AreEqual(1.0f, input.GetInput(nullptr).accel, L"キーとトリガーを足しても 1 を超えない");

            device.pressedKeys.clear();
            device.rightTrigger = 0.05f;
            Assert::AreEqual(0.0f, input.GetInput(nullptr).accel, L"わずかな踏み込みは無視する");
        }

        TEST_METHOD(ADTurnLeftAndRight)
        {
            FakeInputDevice device;
            PlayerInput input(device);

            device.pressedKeys = { VK_A };
            Assert::AreEqual(1.0f, input.GetInput(nullptr).turn, L"A は左（+1）");

            device.pressedKeys = { VK_D };
            Assert::AreEqual(-1.0f, input.GetInput(nullptr).turn, L"D は右（-1）");
        }

        TEST_METHOD(StickHasADeadZone)
        {
            FakeInputDevice device;
            PlayerInput input(device);

            device.leftStick = { 0.1f, 0.0f };
            Assert::AreEqual(0.0f, input.GetInput(nullptr).turn, L"スティックの小さな傾きは無視する");

            device.leftStick = { 1.0f, 0.0f };
            Assert::AreEqual(-1.0f, input.GetInput(nullptr).turn, L"スティックを右に倒すと右（-1）");
        }

        TEST_METHOD(HandbrakeFromSpaceOrA)
        {
            FakeInputDevice device;
            PlayerInput input(device);

            device.pressedKeys = { VK_SPACE };
            Assert::IsTrue(input.GetInput(nullptr).handbrake, L"Space でサイドブレーキ");

            device.pressedKeys.clear();
            device.pressedButtons = XINPUT_A;
            Assert::IsTrue(input.GetInput(nullptr).handbrake, L"A ボタンでサイドブレーキ");
        }
    };

    TEST_CLASS(AIInputTests)
    {
    public:
        TEST_METHOD(CruisesForward)
        {
            AIInput input([]() { return DirectX::XMFLOAT2{ 0.0f, 1000.0f }; });
            TransformData pose{};

            Assert::AreEqual(0.5f, input.GetInput(&pose).accel, L"AI は巡航速度で前進し続ける");
        }

        TEST_METHOD(AsksForTheTargetEveryTime)
        {
            int askedCount = 0;
            AIInput input([&askedCount]() { ++askedCount; return DirectX::XMFLOAT2{ 0.0f, 1000.0f }; });
            TransformData pose{};

            input.GetInput(&pose);
            input.GetInput(&pose);
            Assert::AreEqual(2, askedCount, L"目標は外から入れてもらわず、毎回自分で聞く");
        }

        TEST_METHOD(NoPoseMeansNoInput)
        {
            AIInput input([]() { return DirectX::XMFLOAT2{ 0.0f, 1000.0f }; });

            const CarInputState state = input.GetInput(nullptr);
            Assert::AreEqual(0.0f, state.accel, L"姿勢が無ければ何もしない");
        }
    };
}
