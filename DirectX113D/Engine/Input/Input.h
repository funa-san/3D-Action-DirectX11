#pragma once
#include <d3d11.h>  // DirectX11を使うためのヘッダーファイル
#include <DirectXMath.h> // DirextXの数学関連のヘッダーファイル
#include "Engine/Input/IInputDevice.h" // キーとボタンの番号もここにある

#include <Xinput.h> //XInputを使うためのヘッダーファイル
#pragma comment (lib, "xinput.lib") //XInputを使うために必要

/**
 * @class Input
 * @brief キーボードとXInputコントローラーの入力状態を管理する（IInputDevice の本物）
 * @details
 * 実体は関数内staticとして保持されるため、初回アクセス時に自動生成され、
 * プログラム終了時に自動で破棄されます。
 * ゲームの側はこのクラスを直接使わず、IInputDevice を通して使う。
 * Instance を呼ぶのは、窓口を組み立てる Application だけ
 */
class Input : public IInputDevice {
private:
	//キー入力情報を保存する変数
	BYTE keyState[256];
	BYTE keyState_old[256];

	//コントローラー入力情報を保存する変数
	XINPUT_STATE controllerState;
	XINPUT_STATE controllerState_old;

	float VibrationTime; //振動の残り継続時間

	Input();
	~Input() override;

	// シングルトンの安全性を担保するためのコピー禁止
	Input(const Input&) = delete;
	Input& operator=(const Input&) = delete;

public:
	/**
	 * @brief 唯一の実体を返す（Application が窓口を組み立てる時だけ使う）
	 */
	static Input& Instance();

	void Update(float dt) override; //更新

	/**
	 * @brief コントローラーの振動を即座に止める
	 * @details シーンを抜ける際など、振動を持ち越したくないタイミングで呼びます。
	 */
	void StopVibration() override;

	//キー入力
	bool GetKeyPress(int key) const override;   //プレス(押している間ずっと)
	bool GetKeyTrigger(int key) const override; //トリガー(押し始めた時)
	bool GetKeyRelease(int key) const override; //リリース(押し終わった時)

	//アナログスティック(コントローラー)
	DirectX::XMFLOAT2 GetLeftAnalogStick() const override;
	DirectX::XMFLOAT2 GetRightAnalogStick() const override;

	//トリガー(コントローラー)
	float GetLeftTrigger() const override;
	float GetRightTrigger() const override;

	//ボタン入力(コントローラー)
	bool GetButtonPress(WORD btn) const override;   //プレス(押している間ずっと)
	bool GetButtonTrigger(WORD btn) const override; //トリガー(押し始めた時)
	bool GetButtonRelease(WORD btn) const override; //リリース(押し終わった時)

	//振動(コントローラー)
	//seconds：振動を継続する時間(単位：秒)
	//power：振動の強さ(0～1)
	void SetVibration(float seconds = 0.1f, float power = 1) override;
};
