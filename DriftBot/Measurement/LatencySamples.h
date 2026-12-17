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
    void Append(const LatencySamples& other);

    bool IsEmpty() const { return m_values.empty(); }
    size_t GetCount() const { return m_values.size(); }

    /**
     * @brief 小さい方から数えて ratio の位置の値（0.5 なら中央値、0.95 なら95パーセンタイル）
     * @return 1つも無ければ 0
     */
    int32_t Percentile(double ratio) const;

    int32_t Max() const { return m_values.empty() ? 0 : *std::max_element(m_values.begin(), m_values.end()); }

    /// @brief 平均（落ちた時の遅れがどれだけ全体を押し上げるかを、RUDP と TCP で比べる時に使う）
    double Mean() const;

    /// @brief thresholdMs より大きい値の数
    size_t CountAbove(int32_t thresholdMs) const;

private:
    std::vector<int32_t> m_values;
};
