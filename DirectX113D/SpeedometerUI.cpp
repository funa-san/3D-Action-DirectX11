#include "SpeedometerUI.h"
#include <algorithm> // std::clamp用

void SpeedometerUI::Init(ID3D11Device* device, float startX, float startY, float scale, float spacing)
{
    for (int i = 0; i < 3; ++i)
    {
        m_digits[i] = std::make_unique<Sprite2D>();
        m_digits[i]->Load(device, "Asset/Texture/Speedometer1.png");
        m_digits[i]->SetScale(scale, scale);
        m_digits[i]->SetPos(startX + (i * spacing), startY);
    }
}

void SpeedometerUI::UpdateSpeed(int speedKmH)
{
    // 安全のためのカンスト処理（0 〜 220 の範囲に収める）
    speedKmH = std::clamp(speedKmH, 0, 220);

    // 桁ごとの数字を抽出
    int digitsValues[3];
    digitsValues[0] = (speedKmH / 100) % 10; // 百の位
    digitsValues[1] = (speedKmH / 10) % 10;  // 十の位
    digitsValues[2] = speedKmH % 10;         // 一の位

    for (int i = 0; i < 3; ++i)
    {
        if (!m_digits[i]) continue;

        m_digits[i]->SetColor(1.0f, 1.0f, 1.0f, 1.0f);

        // 1列に並んだ画像(Speedometer1.png)用のUV切り取り
        // 画像が 1,2,3,4,5,6,7,8,9,0 の順に10等分されている仕様をここで吸収する
        int uvIndex = (digitsValues[i] == 0) ? 9 : (digitsValues[i] - 1);
        m_digits[i]->SetUVRect(uvIndex * 0.1f, 0.0f, 0.1f, 1.0f);
    }
}

void SpeedometerUI::Draw()
{
    for (int i = 0; i < 3; ++i)
    {
        if (m_digits[i]) m_digits[i]->Draw();
    }
}