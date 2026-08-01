#pragma once
#include <chrono>

/**
 * @class TimeManager
 * @brief ゲーム内の時間を管理するシングルトンクラス
 * @details フレームレートの変動に対応するための DeltaTime（経過時間）を計算します。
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
};