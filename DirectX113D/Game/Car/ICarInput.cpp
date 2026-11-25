#include "Game/Car/ICarInput.h"
#include "Engine/Input/IInputDevice.h"
#include <algorithm>
#include <cmath>
#include <DirectXMath.h>

CarInputState PlayerInput::GetInput(const TransformData* carTransform)
{
    CarInputState state;

    // キーボード入力
    if (m_input.GetKeyPress(VK_W)) state.accel += 1.0f;
    if (m_input.GetKeyPress(VK_S)) state.accel -= 1.0f;

    // トリガー入力（右で前進、左で後退）
    float rt = m_input.GetRightTrigger();
    float lt = m_input.GetLeftTrigger();
    if (rt > 0.1f) state.accel += rt;
    if (lt > 0.1f) state.accel -= lt;

    state.accel = std::clamp(state.accel, -1.0f, 1.0f);

    // ステアリング入力
    if (m_input.GetKeyPress(VK_D)) state.turn -= 1.0f;
    if (m_input.GetKeyPress(VK_A)) state.turn += 1.0f;

    float stickX = m_input.GetLeftAnalogStick().x;
    if (std::abs(stickX) > 0.15f) state.turn -= stickX; // デッドゾーン処理

    state.turn = std::clamp(state.turn, -1.0f, 1.0f);

    // サイドブレーキ
    state.handbrake = m_input.GetKeyPress(VK_SPACE) || m_input.GetButtonPress(XINPUT_A);

    return state;
}

CarInputState AIInput::GetInput(const TransformData* carTransform)
{
    CarInputState state;
    if (!carTransform || !m_targetProvider) return state;

    // AIは巡航速度で走り続ける
    state.accel = 0.5f;

    // 目標座標への絶対角度（ラジアン）を計算
    const DirectX::XMFLOAT2 target = m_targetProvider();
    float dx = target.x - carTransform->posX;
    float dz = target.y - carTransform->posZ;
    float targetRotY = std::atan2(dx, dz);
    float currentRotY = DirectX::XMConvertToRadians(carTransform->rotY);

    // 角度の差分を -π 〜 π の範囲に正規化
    float angleDiff = targetRotY - currentRotY;
    while (angleDiff > DirectX::XM_PI)  angleDiff -= DirectX::XM_2PI;
    while (angleDiff < -DirectX::XM_PI) angleDiff += DirectX::XM_2PI;

    // 差分に応じて自動でハンドルを切る
    state.turn = std::clamp(angleDiff * 3.0f, -1.0f, 1.0f);

    return state;
}