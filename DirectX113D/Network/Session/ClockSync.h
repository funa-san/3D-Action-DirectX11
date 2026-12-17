/**
 * @file ClockSync.h
 * @brief サーバー時刻を推定する
 * @details
 * Pingの往復から時差を求める。遅延の揺らぎに強いよう、RTTが最小のサンプルを採用する。
 * 採用するサンプルが入れ替わると求めた時差が数ms飛ぶので、使う時差はそこへ少しずつ寄せる
 * （一気に変えると、他車の先読みの時間も一気に変わり、車が跳ねるため）。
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

    /**
     * @brief 時計合わせをせず、決まった時差を使う（リプレイ用）
     * @details 再生中は合わせる相手のサーバーがいない。記録した時のサーバー時刻を、再生の時刻から求められるようにする
     * @param offsetMs 時差（サーバー時刻 - ローカル時刻）
     */
    void SetFixedOffset(uint32_t offsetMs);

    /**
     * @brief 使う時差を、求めた時差へ少しずつ寄せる（毎フレーム呼ぶ）
     * @details 1秒に SLEW_MS_PER_SEC だけ寄せる。最高速の車でも1秒に約17しか動かないので、見ても分からない
     * @param nowLocalMs 現在のローカル時刻
     */
    void Update(uint32_t nowLocalMs);

    /// @brief 時差が求まっているか
    bool IsSynced() const { return m_sampleCount > 0; }

    /// @brief サーバー時刻をローカル時刻に直す（毎フレーム続けて使う時刻用。寄せている途中の時差を使う）
    uint32_t ToLocalMs(uint32_t serverMs) const { return serverMs - m_offsetMs; }

    /// @brief ローカル時刻をサーバー時刻に直す（送る状態の時刻など、続けて使う時刻用）
    uint32_t ToServerMs(uint32_t localMs) const { return localMs + m_offsetMs; }

    /**
     * @brief サーバー時刻をローカル時刻に直す（GO など、1回だけ変換する時刻用）
     * @details 続けて使わないので跳ねる心配がない。寄せている途中の値ではなく、一番正しい推定をそのまま使う
     * @param serverMs サーバー時刻
     * @return ローカル時刻
     */
    uint32_t ToLocalMsUnsmoothed(uint32_t serverMs) const { return serverMs - m_targetOffsetMs; }

    /// @brief 次のPingまでの間隔（サンプルが集まるまでは短い）
    uint32_t GetPingIntervalMs() const;

    uint32_t GetBestRttMs() const { return m_bestRttMs; }                                ///< 採用中サンプルのRTT
    int32_t GetOffsetMs() const { return static_cast<int32_t>(m_offsetMs); }             ///< 使っている時差（サーバー - ローカル）
    int32_t GetTargetOffsetMs() const { return static_cast<int32_t>(m_targetOffsetMs); } ///< 最小RTTのサンプルから求めた時差
    int32_t GetMaxTargetJumpMs() const { return m_maxTargetJumpMs; }                     ///< 求めた時差が一度に飛んだ量の最大
    int GetSampleCount() const { return m_sampleCount; }                                 ///< 集めたサンプル数

private:
    static constexpr int SAMPLE_COUNT = 8;                 ///< 保持するサンプル数
    static constexpr uint32_t FAST_PING_INTERVAL_MS = 100; ///< 同期中のPing間隔
    static constexpr uint32_t PING_INTERVAL_MS = 500;      ///< 同期後のPing間隔
    static constexpr uint32_t MAX_VALID_RTT_MS = 5000;     ///< これより遅い応答は使わない
    static constexpr float SLEW_MS_PER_SEC = 5.0f;         ///< 使う時差を寄せる速さ（1秒あたり）
    static constexpr int32_t SNAP_THRESHOLD_MS = 50;       ///< これより離れていたら寄せずに合わせる（最初の同期や、回線の経路が変わった時）

    /// @brief 1回分の計測結果
    struct Sample
    {
        uint32_t offsetMs = 0; ///< サーバー時刻 - ローカル時刻（32bitで一周する差分）
        uint32_t rttMs = 0;    ///< 往復時間
    };

    std::array<Sample, SAMPLE_COUNT> m_samples{};
    int m_sampleCount = 0;
    int m_nextIndex = 0;
    uint32_t m_offsetMs = 0;       ///< 使っている時差（求めた時差へ少しずつ寄せる）
    uint32_t m_targetOffsetMs = 0; ///< 最小RTTのサンプルから求めた時差
    uint32_t m_bestRttMs = 0;
    uint32_t m_lastUpdateMs = 0;   ///< 最後に寄せた時刻
    float m_slewBudgetMs = 0.0f;   ///< まだ使っていない、寄せてよい量（1ms 単位で寄せるので端数を貯める）
    int32_t m_maxTargetJumpMs = 0; ///< 求めた時差が一度に飛んだ量の最大（寄せなければ、この分だけ一気に変わっていた）

    /// @brief RTTが最小のサンプルを採用する
    void SelectBestSample();
};