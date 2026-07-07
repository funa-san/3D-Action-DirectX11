#pragma once
#include <DirectXMath.h>
#include <vector>

class Spline
{
private:
    std::vector<DirectX::XMFLOAT3> m_points;

public:
    void AddPoint(const DirectX::XMFLOAT3& p) { m_points.push_back(p); }
    void Clear() { m_points.clear(); }
    const std::vector<DirectX::XMFLOAT3>& GetPoints() const { return m_points; }

    // 指定した割合 t (0.0 ～ 1.0) の位置を Catmull-Rom で計算
    DirectX::XMFLOAT3 GetPoint(int p0, int p1, int p2, int p3, float t) const;
};