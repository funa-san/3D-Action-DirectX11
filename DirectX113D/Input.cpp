#include "Input.h"
#include "TimeManager.h"

Input::Input()
	: keyState{}, keyState_old{}, controllerState{}, controllerState_old{}, VibrationTime(0)
{
}

Input::~Input()
{
	// アプリ終了時に振動が残り続けないようにする
	// StopVibration()は自身のInstance()を参照するため、破棄中は直接停止させる
	XINPUT_VIBRATION vibration = {};
	XInputSetState(0, &vibration);
}

Input& Input::Instance()
{
	// 関数内staticなので、初回アクセス時に生成され、プログラム終了時に自動破棄される
	static Input instance;
	return instance;
}

void Input::Update()
{
	Input& self = Instance();

	//1フレーム前の入力を記録しておく
	for (int i = 0; i < 256; i++)
	{
		self.keyState_old[i] = self.keyState[i];
	}
	self.controllerState_old = self.controllerState;

	//キー入力を更新
	GetKeyboardState(self.keyState);

	HWND foregroundWindow = GetForegroundWindow(); // 現在一番手前にあるウィンドウを取得
	DWORD foregroundPID = 0;
	GetWindowThreadProcessId(foregroundWindow, &foregroundPID); // そのウィンドウのプロセスIDを取得

	// 一番手前にあるウィンドウのプロセスIDが、自分自身のプロセスIDと一致するか確認
	if (foregroundPID == GetCurrentProcessId())
	{
		// アクティブな時だけコントローラーの入力を受け付ける
		if (XInputGetState(0, &(self.controllerState)) != ERROR_SUCCESS)
		{
			ZeroMemory(&(self.controllerState), sizeof(XINPUT_STATE));
		}
	}
	else
	{
		// 非アクティブな時は、入力を強制的にゼロクリアする
		ZeroMemory(&(self.controllerState), sizeof(XINPUT_STATE));
	}

	//振動継続時間をカウント
	if (self.VibrationTime > 0.0f)
	{
		self.VibrationTime -= TimeManager::Instance().GetDeltaTime();
		if (self.VibrationTime <= 0.0f)
		{
			//振動継続時間が経ったので振動を止める
			StopVibration();
		}
	}
}

void Input::StopVibration()
{
	XINPUT_VIBRATION vibration = {};
	XInputSetState(0, &vibration);

	Instance().VibrationTime = 0.0f;
}

//キー入力
bool Input::GetKeyPress(int key) //プレス
{
	if (key < 0 || key > 255) return false;
	return (Instance().keyState[key] & 0x80) != 0;
}
bool Input::GetKeyTrigger(int key) //トリガー
{
	if (key < 0 || key > 255) return false;

	const Input& self = Instance();
	return (self.keyState[key] & 0x80) && !(self.keyState_old[key] & 0x80);
}
bool Input::GetKeyRelease(int key) //リリース
{
	if (key < 0 || key > 255) return false;

	const Input& self = Instance();
	return !(self.keyState[key] & 0x80) && (self.keyState_old[key] & 0x80);
}

//左アナログスティック
DirectX::XMFLOAT2 Input::GetLeftAnalogStick(void)
{
	SHORT x = Instance().controllerState.Gamepad.sThumbLX; // -32768～32767
	SHORT y = Instance().controllerState.Gamepad.sThumbLY; // -32768～32767

	DirectX::XMFLOAT2 res = {};
	res.x = x / 32767.0f; //-1～1
	res.y = y / 32767.0f; //-1～1
	return res;
}
//右アナログスティック
DirectX::XMFLOAT2 Input::GetRightAnalogStick(void)
{
	SHORT x = Instance().controllerState.Gamepad.sThumbRX; // -32768～32767
	SHORT y = Instance().controllerState.Gamepad.sThumbRY; // -32768～32767

	DirectX::XMFLOAT2 res = {};
	res.x = x / 32767.0f; //-1～1
	res.y = y / 32767.0f; //-1～1
	return res;
}

//左トリガー
float Input::GetLeftTrigger(void)
{
	BYTE t = Instance().controllerState.Gamepad.bLeftTrigger; // 0～255
	return t / 255.0f;
}
//右トリガー
float Input::GetRightTrigger(void)
{
	BYTE t = Instance().controllerState.Gamepad.bRightTrigger; // 0～255
	return t / 255.0f;
}

//ボタン入力
bool Input::GetButtonPress(WORD btn) //プレス
{
	return (Instance().controllerState.Gamepad.wButtons & btn) != 0;
}
bool Input::GetButtonTrigger(WORD btn) //トリガー
{
	const Input& self = Instance();
	return (self.controllerState.Gamepad.wButtons & btn) != 0
		&& (self.controllerState_old.Gamepad.wButtons & btn) == 0;
}
bool Input::GetButtonRelease(WORD btn) //リリース
{
	const Input& self = Instance();
	return (self.controllerState.Gamepad.wButtons & btn) == 0
		&& (self.controllerState_old.Gamepad.wButtons & btn) != 0;
}

//振動
void Input::SetVibration(float seconds, float power)
{
	// XINPUT_VIBRATION構造体のインスタンスを作成
	XINPUT_VIBRATION vibration = {};

	// モーターの強度を設定（0～65535）
	vibration.wLeftMotorSpeed = static_cast<WORD>(power * 65535.0f);
	vibration.wRightMotorSpeed = static_cast<WORD>(power * 65535.0f);
	XInputSetState(0, &vibration);

	//振動継続時間を代入
	Instance().VibrationTime = seconds;
}