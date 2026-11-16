/**
 * @file SimulatedLink.h
 * @brief 送る側で、悪い回線（遅れ・揺れ・ロス）を再現する
 * @details
 * クライアントの NetworkDiagnostics は「受け取る側」で遅れとロスを掛ける（自分の画面の見え方を確かめるため）。
 * bot は「送る側」で掛けて、サーバーに悪い回線のパケットを届ける（DriftBot と、ゲームの中の LocalBot が使う）。
 * ゲームの中の bot は、走っている途中で条件を変えられる（SetConditions）。
 * 連番は送る瞬間に UdpConnection が付ける。なので、ここで捨てたパケットは連番を使わず、受け手からは抜けに見えない
 * （受け手の「届かなかった数」は、送った後に回線やサーバーで消えた分だけになる。ここで捨てた数は別に数える）。
 * 同じ理由で、ここで順番を入れ替えても連番の上では入れ替わりに見えないので、順番は保つ。
 * 乱数の種を渡せるので、同じ条件を何度でも再現できる
 */
#pragma once
#include <cstdint>
#include <deque>
#include <random>

template <typename Packet>
class SimulatedLink
{
public:
    /**
     * @param lossRate 捨てる割合（0〜1）
     * @param delayMs 遅らせる時間
     * @param jitterMs 遅らせる時間に足す揺れの最大（0〜この値）
     * @param seed 乱数の種
     */
    SimulatedLink(float lossRate, uint32_t delayMs, uint32_t jitterMs, uint32_t seed)
        : m_lossRate(lossRate), m_delayMs(delayMs), m_jitterMs(jitterMs), m_random(seed) {
    }

    /**
     * @brief 送るパケットを1つ預ける
     * @param packet 送るパケット
     * @param nowMs 今の時刻
     * @return 捨てずに預けたら true
     */
    bool Push(const Packet& packet, uint32_t nowMs)
    {
        if (m_lossRate > 0.0f && std::uniform_real_distribution<float>(0.0f, 1.0f)(m_random) < m_lossRate)
        {
            return false;
        }

        const uint32_t jitter = (m_jitterMs == 0) ? 0 : std::uniform_int_distribution<uint32_t>(0, m_jitterMs)(m_random);
        uint32_t releaseMs = nowMs + m_delayMs + jitter;

        // 前のパケットより先には出さない（順番を保つ）。時刻は32bitで一周するので、差で比べる
        if (!m_queue.empty() && static_cast<int32_t>(releaseMs - m_queue.back().releaseMs) < 0)
        {
            releaseMs = m_queue.back().releaseMs;
        }

        m_queue.push_back({ releaseMs, packet });
        return true;
    }

    /**
     * @brief 時刻が来たパケットを送る
     * @param nowMs 今の時刻
     * @param send パケットを本当に送る関数
     */
    template <typename SendFunc>
    void Flush(uint32_t nowMs, SendFunc&& send)
    {
        while (!m_queue.empty() && static_cast<int32_t>(nowMs - m_queue.front().releaseMs) >= 0)
        {
            send(m_queue.front().packet);
            m_queue.pop_front();
        }
    }

    /// @brief 預かっているパケットを捨てる（レースの合間や切断の時）
    void Clear() { m_queue.clear(); }

    /**
     * @brief 条件を変える（これから預けるパケットから効く。預かり中のものは、決まった時刻に出す）
     * @param lossRate 捨てる割合（0〜1）
     * @param delayMs 遅らせる時間
     * @param jitterMs 遅らせる時間に足す揺れの最大
     */
    void SetConditions(float lossRate, uint32_t delayMs, uint32_t jitterMs)
    {
        m_lossRate = lossRate;
        m_delayMs = delayMs;
        m_jitterMs = jitterMs;
    }

    /// @brief 預かっていて、まだ出していないパケットの数
    size_t GetQueuedCount() const { return m_queue.size(); }

private:
    struct Entry
    {
        uint32_t releaseMs;
        Packet packet;
    };

    float m_lossRate;
    uint32_t m_delayMs;
    uint32_t m_jitterMs;
    std::mt19937 m_random;
    std::deque<Entry> m_queue;
};
