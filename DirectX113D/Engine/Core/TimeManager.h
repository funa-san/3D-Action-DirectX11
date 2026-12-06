#pragma once
#include <chrono>

/**
 * @class TimeManager
 * @brief フレームの経過時間を測り、フレームレートの上限で待つ
 * @details 目標フレームレートは実行時に変更でき、
 *          「フレームレートを変えてもゲームの挙動が変わらないこと」を
 *          その場で検証できるようにしています。
 *
 * 持ち主は Application の1つだけです。測った経過時間（dt）は、
 * Application → SceneManager → Scene → GameObject → Component と **引数で** 渡します。
 *
 * 以前は Singleton で、シーン・部品・入力・通信の13ファイルが `Instance().GetDeltaTime()` を直接読んでいました。
 * それだと、どの処理が時間に頼っているかが引数から見えず、テストで「0.5 秒進めた時」を作れません。
 * 今は dt を受け取る関数に好きな値を渡すだけで、時間を進めたテストが書けます。
 *
 * 今の時刻（ミリ秒）が要る処理は、これとは別の IClock（SceneServices で渡す）を使います。
 * こちらは「前のフレームからどれだけ経ったか」だけを扱います。
 */
class TimeManager
{
private:

    // 経過時間の計測には必ず単調増加する steady_clock を使う。
    // system_clock は NTP 同期や時刻変更で巻き戻るため、dt が負になり得る
    std::chrono::steady_clock::time_point m_prevTime; ///< 前のフレームの時刻
    float m_deltaTime = 0.0f;                         ///< 前のフレームからの経過時間（秒。MAX_DELTA_TIME で頭打ち）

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

    TimeManager() = default;

    // 測っている途中の時刻を2か所で持つと、どちらの dt が正しいか分からなくなるのでコピーしない
    TimeManager(const TimeManager&) = delete;
    TimeManager& operator=(const TimeManager&) = delete;

    /**
     * @brief 測り始める（起動時と、シーンを切り替えた直後に呼ぶ）
     * @details 重い読み込みにかかった時間を、次のフレームの dt に入れないため
     */
    void Init();

    /**
     * @brief 毎フレーム呼んで時間を進める（今の時刻は steady_clock から読む）
     */
    void Update();

    /**
     * @brief 今の時刻を渡して時間を進める
     * @details dt を前の時刻との差にし、0〜0.1 秒に収める。
     *          時刻を外から渡せるので、テストで「止まっていた」「巻き戻った」時の dt を確かめられる
     * @param now 今の時刻
     */
    void Update(std::chrono::steady_clock::time_point now);

    /// @brief dt の上限（秒）。止まっていた後に車が壁を抜けるほど進まないよう、ここで切る
    static constexpr float MAX_DELTA_TIME = 0.1f;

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