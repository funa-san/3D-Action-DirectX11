/**
 * @file CarSendScheduler.h
 * @brief 自車の状態をいつ送るかを決める
 * @details
 * 決まった間隔（30Hz）に加えて、操作が大きく変わった瞬間にも送る。
 * 受け手は最後に届いた操作が続くとみなして自車と同じ物理で先読みしているので、
 * 操作が変わったらすぐ送れば、届かない＝操作は変わっていない、が成り立ち、受け手の前提を送り手が守れる。
 * 操作の変化を送った次のステップでは、もう1回送る（冗長送信）。変化を伝えるパケットが落ちても、1ステップ後に届く。
 * 操作が変わらなくても外れる時（ぶつかった・ダートに入った）のために、受け手の画面での外れを送り手が測り、
 * 閾値を超えたら送る（IEEE 1278.1 DIS のデッドレコニングの閾値）。他車が近い時ほど閾値を小さくする（Cai ら 1999）。
 * 送るかどうかは物理のステップの時刻で決める（同じ状態を2回送らない・FPS で送る間隔が変わらない）。
 */
#pragma once
#include "Domain/Car/CarInputState.h"
#include <array>
#include <cstdint>

class CarSendScheduler
{
public:
    static constexpr float MIN_SEND_RATE_HZ = 1.0f;        ///< 決まった間隔の下限
    static constexpr float MAX_SEND_RATE_HZ = 60.0f;       ///< 決まった間隔の上限（物理と同じ）
    static constexpr float INPUT_CHANGE_THRESHOLD = 0.25f; ///< 操作がこれ以上変わったらすぐ送る（-1〜1 の幅の 1/8）

    static constexpr float DEFAULT_NEAR_DRIFT = 20.0f;     ///< 他車が近い時に許す外れ（当たり判定の余裕 10 の2倍）
    static constexpr float DEFAULT_FAR_DRIFT = 60.0f;      ///< 他車が近くにいない時に許す外れ（車の長さ 280 の約2割）
    static constexpr float DEFAULT_NEAR_DISTANCE = 1000.0f; ///< これより近い他車がいれば「近い」（車の長さの約3.5台分）

    /// @brief 送る理由
    enum class Reason
    {
        None,         ///< 送らない
        Interval,     ///< 決まった間隔が来た
        InputChanged, ///< 操作が大きく変わった
        Drift,        ///< 受け手の画面での外れが閾値を超えた（ぶつかった・ダートに入ったなど）
        Redundant,    ///< 操作の変化を送った次のステップ（変化を伝えるパケットが落ちても届くように）
    };

    /**
     * @brief 今の状態を送るかを決める（物理の直後に毎フレーム呼ぶ）
     * @param stateTimeMs 自車の最新の状態を物理が計算した時刻
     * @param input その状態を計算した時の操作
     * @param driftDistance 受け手の画面での外れ（SenderDeadReckoning::MeasureDrift）
     * @param nearestCarDistance 一番近い他車までの距離（他車がいなければ大きな値）
     * @return 送る理由（送らないなら None）
     */
    Reason Decide(uint32_t stateTimeMs, const CarInputState& input, float driftDistance, float nearestCarDistance);

    /**
     * @brief 送ったことを記録する
     * @param stateTimeMs 送った状態の時刻
     * @param input 送った操作
     * @param reason 送った理由
     * @param nowMs 送った時刻（送った状態がどれだけ古かったかを測る）
     */
    void OnSent(uint32_t stateTimeMs, const CarInputState& input, Reason reason, uint32_t nowMs);

    /// @brief レースごとの記録を捨てる（設定は残す。次の最初の状態は必ず送る）
    void Reset();

    /// @brief 送信の設定と、送った回数・古さ・受け手の画面での外れを表示する
    void DrawDebugGUI();

    static constexpr int DRIFT_HISTORY_SIZE = 120; ///< 外れのグラフに残すステップ数（物理の60Hz で2秒）

    /// @brief 通信モニターに出す数字（直近1秒の集計と、今の外れ）
    struct DisplayStats
    {
        int intervalPerSec = 0;      ///< 決まった間隔で送った回数
        int inputPerSec = 0;         ///< 操作の変化で送った回数
        int driftPerSec = 0;         ///< 外れで送った回数
        int redundantPerSec = 0;     ///< もう1回送った回数
        float stalenessMs = 0.0f;    ///< 送った状態の古さの平均
        float drift = 0.0f;          ///< 受け手の画面での、今の外れ
        float driftThreshold = 0.0f; ///< 今の閾値（他車が近いかで変わる）
        float maxDrift = 0.0f;       ///< 直近1秒の外れの最大
    };

    /// @brief 通信モニターに出す数字
    DisplayStats GetDisplayStats() const;

    const float* GetDriftHistory() const { return m_driftHistory.data(); } ///< 外れの履歴（物理のステップごと）
    int GetDriftHistoryOffset() const { return m_driftHistoryOffset; }     ///< 履歴の書き込み位置

private:
    static constexpr uint32_t STATS_WINDOW_MS = 1000; ///< 回数と古さを集計する長さ

    // ---- 設定 ----
    float m_sendRateHz = 30.0f;           ///< 決まった間隔（ドリフト中の向きの変化を追えるよう30Hz）
    bool m_sendOnInputChange = true;      ///< 操作が変わったらすぐ送るか（切ると決まった間隔だけ。違いを測るため）
    bool m_resendAfterInputChange = true; ///< 操作の変化を送った次のステップで、もう1回送るか（切ると1回だけ。違いを測るため）
    bool m_sendOnDrift = true;            ///< 受け手の画面での外れが閾値を超えたら送るか（切ると違いを測れる）
    float m_nearDrift = DEFAULT_NEAR_DRIFT;       ///< 他車が近い時に許す外れ
    float m_farDrift = DEFAULT_FAR_DRIFT;         ///< 他車が近くにいない時に許す外れ
    float m_nearDistance = DEFAULT_NEAR_DISTANCE; ///< これより近い他車がいれば「近い」

    // ---- 最後に送ったもの ----
    bool m_hasSent = false;          ///< このレースで1回でも送ったか
    uint32_t m_lastSentStateMs = 0;  ///< 最後に送った状態の時刻
    CarInputState m_lastSentInput;   ///< 最後に送った操作
    bool m_hasPendingResend = false; ///< 次のステップでもう1回送るか（操作の変化を送った直後だけ true）

    // ---- 計測（直近1秒） ----
    uint32_t m_windowStartMs = 0;       ///< 集計を始めた時刻
    int m_intervalSends = 0;            ///< 決まった間隔で送った回数
    int m_inputSends = 0;               ///< 操作の変化で送った回数
    int m_driftSends = 0;               ///< 外れで送った回数
    int m_redundantSends = 0;           ///< 操作の変化の次のステップで、もう1回送った回数
    uint32_t m_stalenessSumMs = 0;      ///< 送った状態の古さの合計
    float m_maxDrift = 0.0f;            ///< 送る直前の外れの最大
    int m_intervalSendsPerSec = 0;      ///< 表示用：決まった間隔で送った回数（1秒あたり）
    int m_inputSendsPerSec = 0;         ///< 表示用：操作の変化で送った回数（1秒あたり）
    int m_driftSendsPerSec = 0;         ///< 表示用：外れで送った回数（1秒あたり）
    int m_redundantSendsPerSec = 0;     ///< 表示用：もう1回送った回数（1秒あたり）
    float m_averageStalenessMs = 0.0f;  ///< 表示用：送った状態の古さの平均
    float m_maxDriftPerSec = 0.0f;      ///< 表示用：直近1秒の外れの最大
    float m_lastDrift = 0.0f;           ///< 表示用：最後に測った外れ
    float m_lastDriftThreshold = 0.0f;  ///< 表示用：最後に使った閾値
    std::array<float, DRIFT_HISTORY_SIZE> m_driftHistory{}; ///< 表示用：外れの履歴（物理のステップごと）
    int m_driftHistoryOffset = 0;                           ///< 表示用：履歴の書き込み位置
    uint32_t m_lastHistoryStateMs = 0;                      ///< 表示用：最後に履歴へ足した状態の時刻

    /// @brief 最後に送った操作から、大きく変わったか
    bool IsInputChanged(const CarInputState& input) const;

    /// @brief 決まった間隔（ms）
    uint32_t GetIntervalMs() const;

    /**
     * @brief 許す外れ（他車が近いほど小さくする。当たり判定は各自の画面で行うので、近い時の外れは当たり方の食い違いになる）
     * @param nearestCarDistance 一番近い他車までの距離
     */
    float GetDriftThreshold(float nearestCarDistance) const;
};