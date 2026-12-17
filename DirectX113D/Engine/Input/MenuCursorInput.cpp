#include "Engine/Input/MenuCursorInput.h"
#include "Engine/Input/IInputDevice.h"

#include <cmath>

int MenuCursorInput::Read(const IInputDevice& input)
{
    // 十字キー・上下キーは押した瞬間だけ、スティックは倒しっぱなしでは1回だけ
    const float stickY = input.GetLeftAnalogStick().y;
    const bool canUseStick = !m_isStickHeld;
    const bool upInput = input.GetKeyTrigger(VK_UP) || input.GetButtonTrigger(XINPUT_UP) || (stickY > STICK_PRESS && canUseStick);
    const bool downInput = input.GetKeyTrigger(VK_DOWN) || input.GetButtonTrigger(XINPUT_DOWN) || (stickY < -STICK_PRESS && canUseStick);

    if (std::abs(stickY) < STICK_RELEASE) m_isStickHeld = false; // スティックが戻ったら、また動かせる
    if (std::abs(stickY) > STICK_PRESS) m_isStickHeld = true;

    if (upInput) return -1;
    if (downInput) return 1;
    return 0;
}
