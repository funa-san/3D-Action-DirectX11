#include "TimeManager.h"

void TimeManager::Init()
{
    // 現在の時間を記録
    m_prevTime = std::chrono::system_clock::now();
    m_deltaTime = 1.0f / 60.0f; // 最初のフレームは仮で60FPSの時間を設定
}

void TimeManager::Update()
{
    // 現在の時間を取得
    auto currentTime = std::chrono::system_clock::now();

    // 前回から今回までの時間を計算し、float（秒）に変換
    std::chrono::duration<float> elapsed = currentTime - m_prevTime;
    m_deltaTime = elapsed.count();

    // 次のフレームのために記録を更新
    m_prevTime = currentTime;

    // クランプ
    // デバッグでブレークポイントを止めた時や、極端な処理落ちが起きた時に
    // 車が亜空間に吹っ飛ぶのを防ぐため、最大でも10FPS相当で頭打ちにする
    if (m_deltaTime > 0.1f)
    {
        m_deltaTime = 0.1f;
    }
}