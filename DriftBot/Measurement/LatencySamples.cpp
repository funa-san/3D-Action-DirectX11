#include "Measurement/LatencySamples.h"

void LatencySamples::Append(const LatencySamples& other)
{
    m_values.insert(m_values.end(), other.m_values.begin(), other.m_values.end());
}

int32_t LatencySamples::Percentile(double ratio) const
{
    if (m_values.empty()) return 0;

    std::vector<int32_t> sorted = m_values;
    const size_t index = std::min(sorted.size() - 1, static_cast<size_t>(ratio * static_cast<double>(sorted.size())));
    std::nth_element(sorted.begin(), sorted.begin() + static_cast<std::ptrdiff_t>(index), sorted.end());
    return sorted[index];
}

double LatencySamples::Mean() const
{
    if (m_values.empty()) return 0.0;
    double total = 0.0;
    for (const int32_t value : m_values) total += value;
    return total / static_cast<double>(m_values.size());
}

size_t LatencySamples::CountAbove(int32_t thresholdMs) const
{
    return static_cast<size_t>(std::count_if(m_values.begin(), m_values.end(), [&](int32_t v) { return v > thresholdMs; }));
}
