#include "ScreenLayout.h"

ScreenLayout ScreenLayout::Calculate(UINT backBufferWidth, UINT backBufferHeight)
{
    ScreenLayout layout;
    if (backBufferWidth == 0 || backBufferHeight == 0) return layout;

    const float screenW = static_cast<float>(backBufferWidth);
    const float screenH = static_cast<float>(backBufferHeight);

    const float targetAspect = VIRTUAL_WIDTH / VIRTUAL_HEIGHT;
    const float screenAspect = screenW / screenH;

    if (screenAspect > targetAspect)
    {
        // 画面が想定より横長：高さを基準に合わせ、左右へ黒帯を出す
        layout.scale = screenH / VIRTUAL_HEIGHT;
    }
    else
    {
        // 画面が想定より縦長：幅を基準に合わせ、上下へ黒帯を出す
        layout.scale = screenW / VIRTUAL_WIDTH;
    }

    layout.width = VIRTUAL_WIDTH * layout.scale;
    layout.height = VIRTUAL_HEIGHT * layout.scale;

    // 黒帯が左右（上下）均等になるよう中央へ寄せる
    layout.offsetX = (screenW - layout.width) * 0.5f;
    layout.offsetY = (screenH - layout.height) * 0.5f;

    return layout;
}