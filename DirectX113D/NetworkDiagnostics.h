/**
 * @file NetworkDiagnostics.h
 * @brief 通信品質の計測（Ping・帯域）と障害シミュレーションを担当するクラス
 * @details
 * 「通信を行う本体のロジック」と「それを観測・妨害するデバッグ機能」は
 * 変更される理由が異なるため、単一責任の原則に従って分離しています。
 * MultiplayerManagerからImGuiへの依存を追い出すことも目的で、
 * 製品ビルドではこのクラスごと無効化することが容易になります。
 */
#pragma once
#include <chrono>
#include <cstdint>
#include <random>

class NetworkManager;

class NetworkDiagnostics
{
public:
    // 通信品質グラフのサンプル数
    static constexpr int HISTORY_SIZE = 90;

private:
    // Pingを送信する間隔（秒）
    static constexpr float PING_INTERVAL_SEC = 0.5f;

    // 帯域を集計する間隔（秒）
    static constexpr float BANDWIDTH_SAMPLE_SEC = 0.1f;

    // --- Ping計測 ---
    float m_pingTimer = 0.0f;
    float m_currentPing = 0.0f;
    float m_pingHistory[HISTORY_SIZE] = {};
    int   m_pingHistoryOffset = 0;
    std::chrono::steady_clock::time_point m_lastPingTime;

    // --- 帯域計測 ---
    float m_txBytesAcc = 0.0f;
    float m_rxBytesAcc = 0.0f;
    float m_txKbps = 0.0f;
    float m_rxKbps = 0.0f;
    float m_txHistory[HISTORY_SIZE] = { 0 };
    float m_rxHistory[HISTORY_SIZE] = { 0 };
    int   m_bandwidthOffset = 0;
    float m_bandwidthTimer = 0.0f;

    // --- 障害シミュレータ ---
    int  m_simulatedDropRate = 0;      ///< パケットロス率(%)
    int  m_simulatedLatencyMs = 0;     ///< 人工レイテンシ(ms)
    bool m_simulateDisconnect = false; ///< 回線切断シミュレーション
    bool m_showGhost = false;          ///< 補間前のサーバー座標を可視化

    // 障害シミュレーション専用の乱数エンジン
    // rand()はグローバル状態を共有するうえシードも設定されないため、専用のエンジンを持つ
    std::mt19937 m_simRandomEngine{ std::random_device{}() };
    std::uniform_int_distribution<int> m_dropDist{ 0, 99 };

public:
    /**
     * @brief Ping計測の基準時間を初期化する（接続開始時に呼ぶ）
     */
    void Init();

    // --- 帯域計測 ---
    void AddSentBytes(size_t bytes) { m_txBytesAcc += static_cast<float>(bytes); }
    void AddReceivedBytes(size_t bytes) { m_rxBytesAcc += static_cast<float>(bytes); }

    /**
     * @brief 蓄積した送受信バイト数をKB/sに変換し、グラフ用の履歴へ記録する
     */
    void UpdateBandwidth(float dt);

    // --- Ping計測 ---
    /**
     * @brief Pingを送るべきタイミングかを判定する
     * @details trueを返す際、RTTを算出できるよう送信時刻を記録します。
     * @return 今フレームでPingを送信すべきなら true
     */
    bool ShouldSendPing(float dt);

    /**
     * @brief Pingのエコーが返ってきた時に呼び、RTTを算出して履歴へ記録する
     */
    void OnPingReceived();

    // --- シミュレータへの問い合わせ ---
    /**
     * @brief パケットロスのシミュレーション判定を行う
     * @return このパケットを破棄すべきなら true
     */
    bool ShouldDropPacket();

    std::chrono::milliseconds GetSimulatedLatency() const
    {
        return std::chrono::milliseconds(m_simulatedLatencyMs);
    }
    bool IsSimulatingDisconnect() const { return m_simulateDisconnect; }
    bool IsGhostVisible() const { return m_showGhost; }

    // --- 計測結果の参照（UI表示用） ---
    float GetCurrentPing() const { return m_currentPing; }
    const float* GetPingHistory() const { return m_pingHistory; }
    int GetPingHistoryOffset() const { return m_pingHistoryOffset; }

    /**
     * @brief デバッグ用GUIを描画する
     * @details ImGuiへの依存をこのクラス内だけに閉じ込めるための関数です。
     * @param udpManager 順序検証カウンタの表示・リセットに使用する
     */
    void DrawDebugGUI(NetworkManager& udpManager);
};