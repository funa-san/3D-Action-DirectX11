/**
 * @file CarSendScheduler.h
 * @brief 自車の状態をいつ送るかを決める
 * @details
 * 決まった間隔（30Hz）に加えて、操作が大きく変わった瞬間にも送る。
 * 受け手は「最後に届いた操作が続く」とみなして自車と同じ物理で先読みしているので、
 * 操作が変わったらすぐ送れば「届かない＝操作は変わっていない」が成り立ち、受け手の前提を送り手が守れる。
 * 操作の変化を送った次のステップでは、もう1回送る（冗長送信）。変化を伝えるパケットが落ちても、1ステップ後に届く。
 * 送るかどうかは物理のステップの時刻で決める（同じ状態を2回送らない・FPS で送る間隔が変わらない）。
 */
#pragma once
#include "ICarInput.h"

#include <cstdint>

class CarSendScheduler
{
public:
    static constexpr float MIN_SEND_RATE_HZ = 1.0f;        ///< 決まった間隔の下限
    static constexpr float MAX_SEND_RATE_HZ = 60.0f;       ///< 決まった間隔の上限（物理と同じ）
    static constexpr float INPUT_CHANGE_THRESHOLD = 0.25f; ///< 操作がこれ以上変わったらすぐ送る（-1〜1 の幅の 1/8）

    /// @brief 送る理由
    enum class Reason
    {
        None,         ///< 送らない
        Interval,     ///< 決まった間隔が来た
        InputChanged, ///< 操作が大きく変わった
        Redundant,    ///< 操作の変化を送った次のステップ（変化を伝えるパケットが落ちても届くように）
    };

    /**
     * @brief 今の状態を送るかを決める（物理の直後に毎フレーム呼ぶ）
     * @param stateTimeMs 自車の最新の状態を物理が計算した時刻
     * @param input その状態を計算した時の操作
     * @return 送る理由（送らないなら None）
     */
    Reason Decide(uint32_t stateTimeMs, const CarInputState& input) const;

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

    /// @brief 送信の設定と、送った回数・古さを表示する
    void DrawDebugGUI();

private:
    static constexpr uint32_t STATS_WINDOW_MS = 1000; ///< 回数と古さを集計する長さ

    // ---- 設定 ----
    float m_sendRateHz = 30.0f;           ///< 決まった間隔（ドリフト中の向きの変化を追えるよう30Hz）
    bool m_sendOnInputChange = true;      ///< 操作が変わったらすぐ送るか（切ると決まった間隔だけ。違いを測るため）
    bool m_resendAfterInputChange = true; ///< 操作の変化を送った次のステップで、もう1回送るか（切ると1回だけ。違いを測るため）

    // ---- 最後に送ったもの ----
    bool m_hasSent = false;          ///< このレースで1回でも送ったか
    uint32_t m_lastSentStateMs = 0;  ///< 最後に送った状態の時刻
    CarInputState m_lastSentInput;   ///< 最後に送った操作
    bool m_hasPendingResend = false; ///< 次のステップでもう1回送るか（操作の変化を送った直後だけ true）

    // ---- 計測（直近1秒） ----
    uint32_t m_windowStartMs = 0;       ///< 集計を始めた時刻
    int m_intervalSends = 0;            ///< 決まった間隔で送った回数
    int m_inputSends = 0;               ///< 操作の変化で送った回数
    int m_redundantSends = 0;           ///< 操作の変化の次のステップで、もう1回送った回数
    uint32_t m_stalenessSumMs = 0;      ///< 送った状態の古さの合計
    int m_intervalSendsPerSec = 0;      ///< 表示用：決まった間隔で送った回数（1秒あたり）
    int m_inputSendsPerSec = 0;         ///< 表示用：操作の変化で送った回数（1秒あたり）
    int m_redundantSendsPerSec = 0;     ///< 表示用：もう1回送った回数（1秒あたり）
    float m_averageStalenessMs = 0.0f;  ///< 表示用：送った状態の古さの平均

    /// @brief 最後に送った操作から、大きく変わったか
    bool IsInputChanged(const CarInputState& input) const;

    /// @brief 決まった間隔（ms）
    uint32_t GetIntervalMs() const;
};