/**
 * @file NetworkDiagnostics.h
 * @brief 通信の計測（Ping・帯域）と障害シミュレーション
 * @details 通信本体とデバッグ機能を分け、ImGuiへの依存をこのクラスに閉じ込める
 */
#pragma once
#include <chrono>
#include <cstdint>
#include <random>

class ClockSync;

class NetworkDiagnostics
{
public:
    static constexpr int HISTORY_SIZE = 90; ///< グラフのサンプル数

    void AddSentBytes(size_t bytes) { m_txBytesAcc += static_cast<float>(bytes); }     ///< 送信バイト数を加算する
    void AddReceivedBytes(size_t bytes) { m_rxBytesAcc += static_cast<float>(bytes); } ///< 受信バイト数を加算する

    /// @brief 溜めたバイト数を KB/s に換算して履歴へ記録する
    void UpdateBandwidth(float dt);

    /**
     * @brief Pingの応答からRTTを記録する
     * @param sentTimeMs パケットに入れて往復させた送信時刻
     */
    void OnPingReceived(uint32_t sentTimeMs);

    /**
     * @brief パケットロスを再現するか判定する
     * @details
     * 連続ロスの長さが1なら、1つずつ独立に落とす。
     * 2以上なら Gilbert-Elliott モデルで「届く状態」と「落ちる状態」を行き来し、
     * 落ちる状態に入るとしばらく続けて落とす（実際の回線では、混雑や電波の切れ目でまとめて落ちる）
     * @return 捨てるべきなら true
     */
    bool ShouldDropPacket();

    /**
     * @brief 1つのパケットに掛ける遅れを決める（人工遅延 ± 揺れ）
     * @details 揺れがあるとパケットごとに遅れが違うので、後から送ったものが先に届くことがある
     * @return 受信から反映までの遅れ（0 未満にはしない）
     */
    std::chrono::milliseconds NextPacketDelay();

    /// @brief 人工レイテンシの量
    std::chrono::milliseconds GetSimulatedLatency() const { return std::chrono::milliseconds(m_simulatedLatencyMs); }

    /// @brief 人工遅延の揺れ幅(±ms)
    int GetSimulatedJitterMs() const { return m_simulatedJitterMs; }

    /// @brief 人工パケットロスの割合(%)
    int GetSimulatedDropRate() const { return m_simulatedDropRate; }

    /// @brief 続けて落とすパケットの数の平均
    int GetSimulatedBurstLength() const { return m_simulatedBurstLength; }

    bool IsSimulatingDisconnect() const { return m_simulateDisconnect; } ///< 切断テスト中か
    /// @brief 切断テストを止める（新しい接続を始める時に呼ぶ）
    void StopDisconnectSimulation() { m_simulateDisconnect = false; }
    bool IsGhostVisible() const { return m_showGhost; }                  ///< 補間前の座標を表示するか

    float GetCurrentPing() const { return m_currentPing; }           ///< 最新のRTT(ms)
    const float* GetPingHistory() const { return m_pingHistory; }    ///< RTTの履歴
    int GetPingHistoryOffset() const { return m_pingHistoryOffset; } ///< 履歴の書き込み位置
    float GetTxKbps() const { return m_txKbps; }                     ///< 送信の通信量（KB/s）
    float GetRxKbps() const { return m_rxKbps; }                     ///< 受信の通信量（KB/s）

    /// @brief 再現したパケットロスの実績（ロスの設定を変えると数え直す）
    struct LossStats
    {
        int judged = 0;          ///< 判定したパケットの数
        int dropped = 0;         ///< そのうち落とした数
        float averageRun = 0.0f; ///< 続けて落とした数の平均
        int longestRun = 0;      ///< 続けて落とした数の最大
    };

    /// @brief 再現したパケットロスの実績
    LossStats GetLossStats() const;

    /**
     * @brief デバッグ用GUIを描画する
     * @details 座標の送信の設定は CarSendScheduler が表示する
     * @param malformedPacketCount サイズが合わずに捨てたUDPパケットの数
     * @param clockSync 時計合わせの状態表示に使う
     */
    void DrawDebugGUI(int malformedPacketCount, const ClockSync& clockSync);

    /**
     * @brief ロス・続けて落とす数・人工遅延・揺れのスライダーと、実際に落とした数を描く
     * @details 通信のデバッグUIと、リプレイの画面（記録した通信に悪い回線を足す）の両方で使う
     */
    void DrawImpairmentGUI();

private:
    static constexpr float BANDWIDTH_SAMPLE_SEC = 0.1f; ///< 帯域の集計間隔
    static constexpr uint32_t MAX_VALID_RTT_MS = 5000;  ///< これを超えるRTTは記録しない
    static constexpr int MAX_BURST_LENGTH = 10;         ///< 連続ロスの長さの上限（スライダーの右端）

    // ---- Ping ----
    float m_currentPing = 0.0f;
    float m_pingHistory[HISTORY_SIZE] = {};
    int   m_pingHistoryOffset = 0;

    // ---- 帯域 ----
    float m_txBytesAcc = 0.0f;
    float m_rxBytesAcc = 0.0f;
    float m_txKbps = 0.0f;
    float m_rxKbps = 0.0f;
    float m_txHistory[HISTORY_SIZE] = {};
    float m_rxHistory[HISTORY_SIZE] = {};
    int   m_bandwidthOffset = 0;
    float m_bandwidthTimer = 0.0f;

    // ---- 障害シミュレータ ----
    int  m_simulatedDropRate = 0;      ///< パケットロス率(%)
    int  m_simulatedBurstLength = 1;   ///< 続けて落とすパケットの数の平均（1 なら独立に落とす）
    int  m_simulatedLatencyMs = 0;     ///< 人工レイテンシ(ms)
    int  m_simulatedJitterMs = 0;      ///< 人工遅延の揺れ幅(±ms)
    bool m_simulateDisconnect = false; ///< 切断テスト
    uint32_t m_disconnectStartMs = 0;  ///< 切断テストを始めた時刻
    bool m_showGhost = false;          ///< 補間前の座標を表示

    // ---- 再現したロスの記録（設定どおりに落ちているかを画面で確かめる） ----
    bool m_isInLossBurst = false; ///< いま「落ちる状態」か
    int  m_lossJudged = 0;        ///< 判定したパケットの数
    int  m_lossDropped = 0;       ///< そのうち落とした数
    int  m_lossRunCount = 0;      ///< 落としたかたまりの数（平均で何個続けて落ちたかを出すのに使う）
    int  m_currentLossRun = 0;    ///< いま続けて落としている数
    int  m_longestLossRun = 0;    ///< 続けて落とした数の最大

    std::mt19937 m_simRandomEngine{ std::random_device{}() }; ///< シミュレーション専用の乱数
    std::uniform_int_distribution<int> m_dropDist{ 0, 99 };
    std::uniform_real_distribution<double> m_chanceDist{ 0.0, 1.0 }; ///< 状態を切り替えるかの判定

    /**
     * @brief 1つのパケットの判定結果を記録する
     * @param isDropped 落としたか
     */
    void RecordLossResult(bool isDropped);

    /// @brief ロスの記録を消す（設定を変えた時）
    void ResetLossStats();
};