#include "Engine/Utility/CollisionDetector.h"

OBB2D CollisionDetector::CreateOBB2D(float posX, float posZ, float rotY_Deg, float halfWidth, float halfLength)
{
    OBB2D obb;
    obb.center = { posX, posZ };
    obb.extents[0] = halfWidth;
    obb.extents[1] = halfLength;

    float rad = DirectX::XMConvertToRadians(rotY_Deg);

    // cos^2 + sin^2 = 1 のため、生成されたベクトルは最初から正規化（長さ1）されている
    obb.axis[0] = { cos(rad), -sin(rad) };
    obb.axis[1] = { sin(rad), cos(rad) };

    return obb;
}

bool CollisionDetector::CheckOBBCollision(const OBB2D& a, const OBB2D& b)
{
    DirectX::XMFLOAT2 axes[4] = { a.axis[0], a.axis[1], b.axis[0], b.axis[1] };
    DirectX::XMFLOAT2 v(b.center.x - a.center.x, b.center.y - a.center.y);

    for (int i = 0; i < 4; ++i)
    {
        // axesのベクトルはCreateOBB2Dの時点で正規化済みのため、sqrtによる再計算を省略して高速化
        const DirectX::XMFLOAT2& axis = axes[i];

        // 中心間の距離ベクトルを現在の判定軸に投影
        float dist = std::abs(v.x * axis.x + v.y * axis.y);

        float rA = a.extents[0] * std::abs(a.axis[0].x * axis.x + a.axis[0].y * axis.y) +
            a.extents[1] * std::abs(a.axis[1].x * axis.x + a.axis[1].y * axis.y);
        float rB = b.extents[0] * std::abs(b.axis[0].x * axis.x + b.axis[0].y * axis.y) +
            b.extents[1] * std::abs(b.axis[1].x * axis.x + b.axis[1].y * axis.y);

        if (dist > (rA + rB))
        {
            return false;
        }
    }
    return true;
}