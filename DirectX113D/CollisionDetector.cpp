#include "CollisionDetector.h"

OBB2D CollisionDetector::CreateOBB2D(float posX, float posZ, float rotY_Deg, float halfWidth, float halfLength)
{
    OBB2D obb;
    obb.center = { posX, posZ };
    obb.extents[0] = halfWidth;
    obb.extents[1] = halfLength;

    // 角度をラジアンに変換して、向いている方向のベクトルを作る
    float rad = DirectX::XMConvertToRadians(rotY_Deg);
    obb.axis[0] = { cos(rad), -sin(rad) }; // 右方向ベクトル
    obb.axis[1] = { sin(rad), cos(rad) };  // 前方向ベクトル

    return obb;
}

bool CollisionDetector::CheckOBBCollision(const OBB2D& a, const OBB2D& b)
{
    // 判定に使用する4つの軸
    DirectX::XMFLOAT2 axes[4] = { a.axis[0], a.axis[1], b.axis[0], b.axis[1] };

    // 中心点の差分ベクトル
    DirectX::XMFLOAT2 v(b.center.x - a.center.x, b.center.y - a.center.y);

    for (int i = 0; i < 4; ++i)
    {
        // 軸ベクトルの長さを計算し正規化する
        float length = sqrt(axes[i].x * axes[i].x + axes[i].y * axes[i].y);
        if (length < 0.0001f) continue;
        DirectX::XMFLOAT2 axis(axes[i].x / length, axes[i].y / length);

        // 中心間の距離ベクトルを現在の判定軸に投影
        float dist = std::abs(v.x * axis.x + v.y * axis.y);

        // AとBのそれぞれの箱の半分を現在の判定軸に投影した長さの合計を計算
        float rA = a.extents[0] * std::abs(a.axis[0].x * axis.x + a.axis[0].y * axis.y) +
            a.extents[1] * std::abs(a.axis[1].x * axis.x + a.axis[1].y * axis.y);
        float rB = b.extents[0] * std::abs(b.axis[0].x * axis.x + b.axis[0].y * axis.y) +
            b.extents[1] * std::abs(b.axis[1].x * axis.x + b.axis[1].y * axis.y);

        // 中心間の投影距離が半径の合計より大きければそこに隙間が存在する
        if (dist > (rA + rB))
        {
            //1つでも隙間が見つかったら絶対に衝突していない
            return false;
        }
    }
    // 4つの軸すべてで隙間が見つからなかった場合衝突しているとみなす
    return true;
}