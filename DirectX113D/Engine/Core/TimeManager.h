#pragma once
#include <chrono>

/**
 * @class TimeManager
 * @brief ゲーム内の時間を管理するシングルトンクラス
 * @details DeltaTime（経過時間）の計算と、フレームリミッターを提供します。
 *          目標フレームレートは実行時に変更でき、
 *          「フレームレートを変えてもゲームの挙動が変わらないこと」を
 *          その場で検証できるようにしています。
 */
class TimeManager
{
    // 直す候補（ARCHITECTURE.md の「Singleton の仕分け」）：経過時間をあちこちで直接読むので、テストで時間を進められない。
    // 新しく書く部品は、経過時間を引数で受け取るか IClock を使い、ここを直接読まない
private:
    TimeManager() = default;
    ~TimeManager() = default;

    // コピー禁止
    TimeManager(const TimeManager&) = delete;
    TimeManager& operator=(const TimeManager&) = delete;

    // 経過時間の計測には必ず単調増加する steady_clock を使う。
    // system_clock は NTP 同期や時刻変更で巻き戻るため、dt が負になり得る
    std::chrono::steady_clock::time_point m_prevTime; ///< 前のフレームの時刻
    float m_deltaTime = 0.0f;                         ///< 前のフレームからの経過時間（秒。0.1 秒で頭打ち）

    std::chrono::steady_clock::time_point m_frameStartTime; ///< フレーム待機の基準時間

    // 目標フレームレート。デバッグUIから実行時に変更するため、
    // constexpr ではなくメンバとして保持する。
    // 0以下のときはリミッターを掛けない（無制限）
    float m_targetFps = 60.0f; ///< 目標フレームレート（0 ならリミッターを掛けない）

public:
    static constexpr float DEFAULT_TARGET_FPS = 60.0f; ///< 起動時の目標フレームレート

    /// スライダーの下限。dt のクランプ値(0.1秒 = 10FPS相当)に近づけすぎると、
    /// 常にクランプが効いてスローモーションになってしまうため余裕を持たせる
    static constexpr float MIN_TARGET_FPS = 15.0f;
    static constexpr float MAX_TARGET_FPS = 240.0f; ///< スライダーの上限

    /// @brief ただ1つのインスタンス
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
     */
    float GetDeltaTime() const { return m_deltaTime; }

    /**
     * @brief 目標フレームレートを設定する
     * @param fps 目標FPS。0以下を渡すとリミッターを無効化する
     */
    void SetTargetFps(float fps)
    {
        if (fps <= 0.0f) { m_targetFps = 0.0f; return; } // 無制限
        if (fps < MIN_TARGET_FPS) fps = MIN_TARGET_FPS;
        if (fps > MAX_TARGET_FPS) fps = MAX_TARGET_FPS;
        m_targetFps = fps;
    }

    /**
     * @brief 現在の目標フレームレートを取得する（0ならリミッター無効）
     */
    float GetTargetFps() const { return m_targetFps; }

    /**
     * @brief 目標フレームレートになるようにフレーム末尾で待機する
     * @details 大部分をSleepでCPUに譲り、残りをスピンウェイトして精度を出します。
     */
    void WaitForNextFrame();
};