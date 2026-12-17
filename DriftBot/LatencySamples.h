/**
 * @file LatencySamples.h
 * @brief 遅れの計測値を集めて、中央値・95パーセンタイル・最大を出す
 * @details 平均は、まれな大きな遅れに引っ張られて「普段どうか」も「最悪どうか」も分からなくなる。なので分布の位置で見る
 */
#pragma once
#include <algorithm>
#include <cstdint>
#include <vector>

class LatencySamples
{
public:
    void Add(int32_t valueMs) { m_values.push_back(valueMs); }

    /// @brief 別の計測値をまとめて足す（全 bot の合計を出す時）
    void Append(const LatencySamples& other)
    {
        m_values.insert(m_values.end(), other.m_values.begin(), other.m_values.end());
    }

    bool IsEmpty() const { return m_values.empty(); }
    size_t GetCount() const { return m_values.size(); }

    /**
     * @brief 小さい方から数えて ratio の位置の値（0.5 なら中央値、0.95 なら95パーセンタイル）
     * @return 1つも無ければ 0
     */
    int32_t Percentile(double ratio) const
    {
        if (m_values.empty()) return 0;

        std::vector<int32_t> sorted = m_values;
        const size_t index = std::min(sorted.size() - 1, static_cast<size_t>(ratio * static_cast<double>(sorted.size())));
        std::nth_element(sorted.begin(), sorted.begin() + static_cast<std::ptrdiff_t>(index), sorted.end());
        return sorted[index];
    }

    int32_t Max() const { return m_values.empty() ? 0 : *std::max_element(m_values.begin(), m_values.end()); }

    /// @brief 平均（落ちた時の遅れがどれだけ全体を押し上げるかを、RUDP と TCP で比べる時に使う）
    double Mean() const
    {
        if (m_values.empty()) return 0.0;
        double total = 0.0;
        for (const int32_t value : m_values) total += value;
        return total / static_cast<double>(m_values.size());
    }

    /// @brief thresholdMs より大きい値の数
    size_t CountAbove(int32_t thresholdMs) const
    {
        return static_cast<size_t>(std::count_if(m_values.begin(), m_values.end(), [&](int32_t v) { return v > thresholdMs; }));
    }

private:
    std::vector<int32_t> m_values;
};
