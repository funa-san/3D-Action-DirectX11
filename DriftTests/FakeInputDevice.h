/**
 * @file FakeInputDevice.h
 * @brief テスト用の偽物の入力（IInputDevice）
 * @details
 * キーボードもコントローラーも読まない。押しているキー・ボタン・スティック・トリガーはテストが決める。
 * 操作を読む部品が IInputDevice だけに依存しているので、本物の代わりにこれを渡せる（依存性逆転の原則）
 */
#pragma once
#include "Engine/Input/IInputDevice.h"

#include <set>

class FakeInputDevice : public IInputDevice
{
public:
    // ---- テストが決める状態（押している間ずっと） ----
    std::set<int> pressedKeys;                       ///< 押しているキー
    WORD pressedButtons = 0;                         ///< 押しているボタン（XINPUT_A などを | でまとめる）
    DirectX::XMFLOAT2 leftStick = { 0.0f, 0.0f };   ///< 左スティック（-1〜1）
    float leftTrigger = 0.0f;                        ///< 左トリガー（0〜1）
    float rightTrigger = 0.0f;                       ///< 右トリガー（0〜1）

    void Update(float) override {}
    void StopVibration() override {}

    bool GetKeyPress(int key) const override { return pressedKeys.count(key) != 0; }
    bool GetKeyTrigger(int key) const override { return GetKeyPress(key); }
    bool GetKeyRelease(int) const override { return false; }

    DirectX::XMFLOAT2 GetLeftAnalogStick() const override { return leftStick; }
    DirectX::XMFLOAT2 GetRightAnalogStick() const override { return { 0.0f, 0.0f }; }
    float GetLeftTrigger() const override { return leftTrigger; }
    float GetRightTrigger() const override { return rightTrigger; }

    bool GetButtonPress(WORD btn) const override { return (pressedButtons & btn) != 0; }
    bool GetButtonTrigger(WORD btn) const override { return GetButtonPress(btn); }
    bool GetButtonRelease(WORD) const override { return false; }

    void SetVibration(float, float) override {}
};
