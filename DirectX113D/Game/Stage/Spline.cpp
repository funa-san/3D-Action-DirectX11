#include "Game/Stage/Spline.h"

DirectX::XMFLOAT3 Spline::GetPoint(int p0, int p1, int p2, int p3, float t) const
{
    float t2 = t * t;
    float t3 = t2 * t;

    DirectX::XMFLOAT3 result;
    // Catmull-Rom
    result.x = 0.5f * ((2.0f * m_points[p1].x) + (-m_points[p0].x + m_points[p2].x) * t + (2.0f * m_points[p0].x - 5.0f * m_points[p1].x + 4.0f * m_points[p2].x - m_points[p3].x) * t2 + (-m_points[p0].x + 3.0f * m_points[p1].x - 3.0f * m_points[p2].x + m_points[p3].x) * t3);
    result.y = 0.5f * ((2.0f * m_points[p1].y) + (-m_points[p0].y + m_points[p2].y) * t + (2.0f * m_points[p0].y - 5.0f * m_points[p1].y + 4.0f * m_points[p2].y - m_points[p3].y) * t2 + (-m_points[p0].y + 3.0f * m_points[p1].y - 3.0f * m_points[p2].y + m_points[p3].y) * t3);
    result.z = 0.5f * ((2.0f * m_points[p1].z) + (-m_points[p0].z + m_points[p2].z) * t + (2.0f * m_points[p0].z - 5.0f * m_points[p1].z + 4.0f * m_points[p2].z - m_points[p3].z) * t2 + (-m_points[p0].z + 3.0f * m_points[p1].z - 3.0f * m_points[p2].z + m_points[p3].z) * t3);

    return result;
}
