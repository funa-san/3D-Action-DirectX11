#include "TimeManager.h"
#include <thread>

void TimeManager::Init()
{
    // 現在の時間を記録
    m_prevTime = std::chrono::system_clock::now();
    m_deltaTime = 1.0f / 60.0f; // 最初のフレームは仮で60FPSの時間を設定

    // フレームリミッターの基準時間も初期化
    m_frameStartTime = std::chrono::steady_clock::now();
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

void TimeManager::WaitForNextFrame()
{
    const auto targetTime = m_frameStartTime
        + std::chrono::duration_cast<std::chrono::steady_clock::duration>(TARGET_FRAME_TIME);

    while (true)
    {
        const auto now = std::chrono::steady_clock::now();
        if (now >= targetTime) break;

        const auto remain = targetTime - now;
        if (remain > std::chrono::milliseconds(2))
        {
            // 残り時間が十分あるうちはSleepでCPUを解放する
            std::this_thread::sleep_for(remain - std::chrono::milliseconds(1));
        }
        else
        {
            // 最後の数msはSleepの誤差が乗るのでスピンウェイトで詰める
            std::this_thread::yield();
        }
    }

    // 処理落ちしたフレームを取り戻そうとして暴走しないよう、常に現在時刻を基準にする
    m_frameStartTime = std::chrono::steady_clock::now();
}