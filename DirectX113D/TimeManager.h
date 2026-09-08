#pragma once
#include <chrono>

/**
 * @class TimeManager
 * @brief ゲーム内の時間を管理するシングルトンクラス
 * @details フレームレートの変動に対応するための DeltaTime（経過時間）の計算と、
 *          60FPS固定のためのフレームリミッターを提供します。
 */
class TimeManager
{
private:
    TimeManager() = default;
    ~TimeManager() = default;

    // コピー禁止
    TimeManager(const TimeManager&) = delete;
    TimeManager& operator=(const TimeManager&) = delete;

    std::chrono::system_clock::time_point m_prevTime; // 1フレーム前の時間
    float m_deltaTime = 0.0f; // 前フレームからの経過時間

    std::chrono::steady_clock::time_point m_frameStartTime; // フレーム待機の基準時間

    // 目標フレーム時間（60FPS = 約16.67ms）
    static constexpr std::chrono::duration<double> TARGET_FRAME_TIME{ 1.0 / 60.0 };

public:
    static TimeManager& Instance()
    {
        static TimeManager instance;
        return instance;
    }

    /**
     * @brief 時間の初期化（ゲーム開始時に呼ぶ）
     */
    void Init();

    /**
     * @brief 毎フレーム呼んで時間を進める
     */
    void Update();

    /**
     * @brief 前フレームからの経過時間（秒）を取得する
     * @return 経過時間（deltaTime）
     */
    float GetDeltaTime() const { return m_deltaTime; }

    /**
     * @brief 60FPSになるようにフレーム末尾で待機する
     * @details 大部分をSleepでCPUに譲り、残りをスピンウェイトして精度を出します。
     */
    void WaitForNextFrame();
};