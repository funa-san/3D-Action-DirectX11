/**
 * @file ClockSync.h
 * @brief サーバー時刻を推定する
 * @details Pingの往復から時差を求める。遅延の揺らぎに強いよう、RTTが最小のサンプルを採用する
 */
#pragma once
#include <array>
#include <cstdint>

struct PacketPing;

class ClockSync
{
public:
    /// @brief サンプルを捨てて未同期に戻す
    void Reset();

    /**
     * @brief Pingの応答を1件反映する
     * @param ping 往復してきたPing
     * @param receivedLocalMs 受信したローカル時刻
     */
    void AddSample(const PacketPing& ping, uint32_t receivedLocalMs);

    /// @brief 時差が求まっているか
    bool IsSynced() const { return m_sampleCount > 0; }

    /// @brief サーバー時刻をローカル時刻に直す
    uint32_t ToLocalMs(uint32_t serverMs) const { return serverMs - m_offsetMs; }

    /// @brief ローカル時刻をサーバー時刻に直す
    uint32_t ToServerMs(uint32_t localMs) const { return localMs + m_offsetMs; }

    /// @brief 次のPingまでの間隔（サンプルが集まるまでは短い）
    uint32_t GetPingIntervalMs() const;

    uint32_t GetBestRttMs() const { return m_bestRttMs; }                     ///< 採用中サンプルのRTT
    int32_t GetOffsetMs() const { return static_cast<int32_t>(m_offsetMs); } ///< 時差（サーバー - ローカル）
    int GetSampleCount() const { return m_sampleCount; }                     ///< 集めたサンプル数

private:
    static constexpr int SAMPLE_COUNT = 8;                 ///< 保持するサンプル数
    static constexpr uint32_t FAST_PING_INTERVAL_MS = 100; ///< 同期中のPing間隔
    static constexpr uint32_t PING_INTERVAL_MS = 500;      ///< 同期後のPing間隔
    static constexpr uint32_t MAX_VALID_RTT_MS = 5000;     ///< これより遅い応答は使わない

    /// @brief 1回分の計測結果
    struct Sample
    {
        uint32_t offsetMs = 0; ///< サーバー時刻 - ローカル時刻（32bitで一周する差分）
        uint32_t rttMs = 0;    ///< 往復時間
    };

    std::array<Sample, SAMPLE_COUNT> m_samples{};
    int m_sampleCount = 0;
    int m_nextIndex = 0;
    uint32_t m_offsetMs = 0;
    uint32_t m_bestRttMs = 0;

    /// @brief RTTが最小のサンプルを採用する
    void SelectBestSample();
};