/**
 * @file MenuCursorInputTests.cpp
 * @brief メニューの上下選択の入力のテスト（MenuCursorInput に偽物の入力を渡す）
 * @details ロビーのモード選択・部屋の一覧・リザルトの選択が、すべてこの1つを使う
 */
#include <CppUnitTest.h>

#include "Support/FakeInputDevice.h"
#include "Engine/Input/MenuCursorInput.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace MenuCursorInputTests
{
    constexpr int UP = -1;
    constexpr int DOWN = 1;
    constexpr int NONE = 0;

    TEST_CLASS(KeyAndButtonTests)
    {
    public:
        TEST_METHOD(NothingPressedMeansNoMove)
        {
            FakeInputDevice device;
            MenuCursorInput cursor;
            Assert::AreEqual(NONE, cursor.Read(device));
        }

        TEST_METHOD(UpAndDownKeys)
        {
            FakeInputDevice device;
            MenuCursorInput cursor;

            device.pressedKeys = { VK_UP };
            Assert::AreEqual(UP, cursor.Read(device), L"上キーは上（-1）");

            device.pressedKeys = { VK_DOWN };
            Assert::AreEqual(DOWN, cursor.Read(device), L"下キーは下（+1）");
        }

        TEST_METHOD(DpadButtons)
        {
            FakeInputDevice device;
            MenuCursorInput cursor;

            device.pressedButtons = XINPUT_UP;
            Assert::AreEqual(UP, cursor.Read(device), L"十字キーの上");

            device.pressedButtons = XINPUT_DOWN;
            Assert::AreEqual(DOWN, cursor.Read(device), L"十字キーの下");
        }
    };

    TEST_CLASS(StickTests)
    {
    public:
        TEST_METHOD(StickMovesOnceWhileHeld)
        {
            FakeInputDevice device;
            MenuCursorInput cursor;

            device.leftStick = { 0.0f, 1.0f };
            Assert::AreEqual(UP, cursor.Read(device), L"スティックを上に倒すと上");
            Assert::AreEqual(NONE, cursor.Read(device), L"倒しっぱなしでは続けて動かない");

            device.leftStick = { 0.0f, 0.3f };
            Assert::AreEqual(NONE, cursor.Read(device), L"少し戻しただけでは、まだ倒しっぱなし扱い");

            device.leftStick = { 0.0f, 0.0f };
            Assert::AreEqual(NONE, cursor.Read(device), L"中央に戻した");

            device.leftStick = { 0.0f, 1.0f };
            Assert::AreEqual(UP, cursor.Read(device), L"戻してから倒せば、また動く");
        }

        TEST_METHOD(StickDownIsDown)
        {
            FakeInputDevice device;
            MenuCursorInput cursor;

            device.leftStick = { 0.0f, -1.0f };
            Assert::AreEqual(DOWN, cursor.Read(device), L"スティックを下に倒すと下");
        }

        TEST_METHOD(SmallTiltIsIgnored)
        {
            FakeInputDevice device;
            MenuCursorInput cursor;

            device.leftStick = { 0.0f, MenuCursorInput::STICK_PRESS - 0.1f };
            Assert::AreEqual(NONE, cursor.Read(device), L"少し倒しただけでは動かない");
        }

        TEST_METHOD(KeysStillWorkWhileStickIsHeld)
        {
            FakeInputDevice device;
            MenuCursorInput cursor;

            device.leftStick = { 0.0f, 1.0f };
            cursor.Read(device);

            device.pressedKeys = { VK_DOWN };
            Assert::AreEqual(DOWN, cursor.Read(device), L"スティックを倒したままでも、キーは効く");
        }

        TEST_METHOD(ResetAllowsTheNextMove)
        {
            FakeInputDevice device;
            MenuCursorInput cursor;

            device.leftStick = { 0.0f, 1.0f };
            cursor.Read(device);
            cursor.Reset();

            Assert::AreEqual(UP, cursor.Read(device), L"倒しっぱなしの扱いを解けば、すぐ動く");
        }
    };
}
