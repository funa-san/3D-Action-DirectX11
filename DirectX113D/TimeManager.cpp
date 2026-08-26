#include "TimeManager.h"
#include <thread>

void TimeManager::Init()
{
    // 現在の時間を記録
    m_prevTime = std::chrono::system_clock::now();
    m_deltaTime = 1.0f / 60.0f; // 最初のフレームは仮で60FPSの時間を設定
}

void TimeManager::Update()
{
    auto currentTime = std::chrono::system_clock::now();
    std::chrono::duration<float> elapsed = currentTime - m_prevTime;

    m_deltaTime = elapsed.count();
    m_prevTime = currentTime;

    // クランプ処理（ブレークポイント等での亜空間吹っ飛び防止）
    if (m_deltaTime > 0.1f)
    {
        m_deltaTime = 0.1f;
    }
}