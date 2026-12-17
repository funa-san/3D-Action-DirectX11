#include "Engine/Core/TimeManager.h"
#include <thread>

void TimeManager::Init()
{
    m_prevTime = std::chrono::steady_clock::now();
    m_deltaTime = 1.0f / 60.0f; // 最初のフレームは仮で60FPSの時間を設定

    // フレームリミッターの基準時間も初期化
    m_frameStartTime = std::chrono::steady_clock::now();
}

void TimeManager::Update()
{
    Update(std::chrono::steady_clock::now());
}

void TimeManager::Update(std::chrono::steady_clock::time_point now)
{
    const std::chrono::duration<float> elapsed = now - m_prevTime;

    m_deltaTime = elapsed.count();
    m_prevTime = now;

    // 上限クランプ
    if (m_deltaTime > MAX_DELTA_TIME)
    {
        m_deltaTime = MAX_DELTA_TIME;
    }

    // 下限クランプ
    if (m_deltaTime < 0.0f)
    {
        m_deltaTime = 0.0f;
    }
}

void TimeManager::WaitForNextFrame()
{
    // リミッター無効時は待たずに基準時間だけ更新する
    if (m_targetFps <= 0.0f)
    {
        m_frameStartTime = std::chrono::steady_clock::now();
        return;
    }

    const std::chrono::duration<double> targetFrameTime{ 1.0 / static_cast<double>(m_targetFps) };

    const auto targetTime = m_frameStartTime
        + std::chrono::duration_cast<std::chrono::steady_clock::duration>(targetFrameTime);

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

void TimeManager::SetTargetFps(float fps)
{
    if (fps <= 0.0f) { m_targetFps = 0.0f; return; } // 無制限
    if (fps < MIN_TARGET_FPS) fps = MIN_TARGET_FPS;
    if (fps > MAX_TARGET_FPS) fps = MAX_TARGET_FPS;
    m_targetFps = fps;
}
