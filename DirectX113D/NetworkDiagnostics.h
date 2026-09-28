/**
 * @file NetworkDiagnostics.h
 * @brief 通信の計測（Ping・帯域）と障害シミュレーション
 * @details 通信本体とデバッグ機能を分け、ImGuiへの依存をこのクラスに閉じ込める
 */
#pragma once
#include <chrono>
#include <cstdint>
#include <random>

class NetworkManager;
class ClockSync;

class NetworkDiagnostics
{
public:
    static constexpr int HISTORY_SIZE = 90;          ///< グラフのサンプル数
    static constexpr float MIN_SEND_RATE_HZ = 1.0f;  ///< 送信レートの下限
    static constexpr float MAX_SEND_RATE_HZ = 60.0f; ///< 送信レートの上限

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

    bool IsSimulatingDisconnect() const { return m_simulateDisconnect; } ///< 切断テスト中か
    /// @brief 切断テストを止める（新しい接続を始める時に呼ぶ）
    void StopDisconnectSimulation() { m_simulateDisconnect = false; }
    bool IsGhostVisible() const { return m_showGhost; }                  ///< 補間前の座標を表示するか

    float GetCurrentPing() const { return m_currentPing; }           ///< 最新のRTT(ms)
    const float* GetPingHistory() const { return m_pingHistory; }    ///< RTTの履歴
    int GetPingHistoryOffset() const { return m_pingHistoryOffset; } ///< 履歴の書き込み位置

    /**
     * @brief デバッグ用GUIを描画する
     * @param udpManager 順序検証カウンタの表示に使う
     * @param sendRateHz 座標の送信レート（スライダーで書き換える）
     * @param clockSync 時計合わせの状態表示に使う
     */
    void DrawDebugGUI(NetworkManager& udpManager, float& sendRateHz, const ClockSync& clockSync);

private:
    static constexpr float BANDWIDTH_SAMPLE_SEC = 0.1f; ///< 帯域の集計間隔
    static constexpr uint32_t MAX_VALID_RTT_MS = 5000;  ///< これを超えるRTTは記録しない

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
    int  m_simulatedLatencyMs = 0;     ///< 人工レイテンシ(ms)
    int  m_simulatedJitterMs = 0;      ///< 人工遅延の揺れ幅(±ms)
    bool m_simulateDisconnect = false; ///< 切断テスト
    uint32_t m_disconnectStartMs = 0;  ///< 切断テストを始めた時刻
    bool m_showGhost = false;          ///< 補間前の座標を表示

    std::mt19937 m_simRandomEngine{ std::random_device{}() }; ///< シミュレーション専用の乱数
    std::uniform_int_distribution<int> m_dropDist{ 0, 99 };
};