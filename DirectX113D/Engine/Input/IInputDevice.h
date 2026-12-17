/**
 * @file IInputDevice.h
 * @brief キーボードとコントローラーの入力の窓口（インターフェース）
 * @details
 * シーンや部品はこのインターフェースだけを知り、具体的な入力のクラス（Input）には直接依存しない（依存性逆転の原則）。
 * 本物の入力の代わりに、決めた操作を返す偽物を渡せば、操作をなぞるテストやデモも作れる。
 * キーとボタンの番号（VK_A・XINPUT_A など）も、この窓口で使う言葉なのでここに置く
 */
#pragma once
#include <Windows.h>
#include <DirectXMath.h>

//! @name コントローラーのボタン（IInputDevice::GetButtonPress などに渡す番号）
//! @{

/// コントローラーのボタンを表すビット（XInput の wButtons と同じ並び）
#define XINPUT_A              0x1000
#define XINPUT_B              0x2000
#define XINPUT_X              0x4000
#define XINPUT_Y              0x8000
#define XINPUT_UP             0x0001
#define XINPUT_DOWN           0x0002
#define XINPUT_LEFT           0x0004
#define XINPUT_RIGHT          0x0008
#define XINPUT_START          0x0010
#define XINPUT_BACK           0x0020
#define XINPUT_LEFT_THUMB     0x0040 //左スティック押し込み
#define XINPUT_RIGHT_THUMB    0x0080 //右スティック押し込み
#define XINPUT_LEFT_SHOULDER  0x0100 //L
#define XINPUT_RIGHT_SHOULDER 0x0200 //R

//! @}

//! @name キーボードの数字と英字（Windows.h には VK_0 や VK_A が無いので足す）
//! @{

/// キーボードのキーを表す仮想キーコード（数字と英字は ASCII コードと同じ）
#define VK_0 0x30
#define VK_1 0x31
#define VK_2 0x32
#define VK_3 0x33
#define VK_4 0x34
#define VK_5 0x35
#define VK_6 0x36
#define VK_7 0x37
#define VK_8 0x38
#define VK_9 0x39
#define VK_A 0x41
#define VK_B 0x42
#define VK_C 0x43
#define VK_D 0x44
#define VK_E 0x45
#define VK_F 0x46
#define VK_G 0x47
#define VK_H 0x48
#define VK_I 0x49
#define VK_J 0x4A
#define VK_K 0x4B
#define VK_L 0x4C
#define VK_M 0x4D
#define VK_N 0x4E
#define VK_O 0x4F
#define VK_P 0x50
#define VK_Q 0x51
#define VK_R 0x52
#define VK_S 0x53
#define VK_T 0x54
#define VK_U 0x55
#define VK_V 0x56
#define VK_W 0x57
#define VK_X 0x58
#define VK_Y 0x59
#define VK_Z 0x5A

//! @}

/**
 * @class IInputDevice
 * @brief キーボードとコントローラーの入力の窓口（本物は Input、テストでは FakeInputDevice）
 */
class IInputDevice
{
public:
	virtual ~IInputDevice() = default;

	/**
	 * @brief 入力の状態を読み直す（各シーンの Update の最初に1回呼ぶ）
	 * @param dt 前のフレームからの経過時間（秒。振動を止めるまでの時間を数える）
	 */
	virtual void Update(float dt) = 0;

	/// @brief コントローラーの振動を即座に止める（シーンを抜ける時など）
	virtual void StopVibration() = 0;

	// ---- キーボード ----
	virtual bool GetKeyPress(int key) const = 0;   ///< 押している間ずっと
	virtual bool GetKeyTrigger(int key) const = 0; ///< 押し始めた時
	virtual bool GetKeyRelease(int key) const = 0; ///< 離した時

	// ---- コントローラー ----
	virtual DirectX::XMFLOAT2 GetLeftAnalogStick() const = 0;  ///< 左スティック（-1〜1）
	virtual DirectX::XMFLOAT2 GetRightAnalogStick() const = 0; ///< 右スティック（-1〜1）
	virtual float GetLeftTrigger() const = 0;                  ///< 左トリガー（0〜1）
	virtual float GetRightTrigger() const = 0;                 ///< 右トリガー（0〜1）
	virtual bool GetButtonPress(WORD btn) const = 0;           ///< 押している間ずっと
	virtual bool GetButtonTrigger(WORD btn) const = 0;         ///< 押し始めた時
	virtual bool GetButtonRelease(WORD btn) const = 0;         ///< 離した時

	/**
	 * @brief コントローラーを振動させる
	 * @param seconds 振動を続ける時間（秒）
	 * @param power 振動の強さ（0〜1）
	 */
	virtual void SetVibration(float seconds = 0.1f, float power = 1.0f) = 0;
};
