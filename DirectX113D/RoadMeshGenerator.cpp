#include "RoadMeshGenerator.h"

void RoadMeshGenerator::Generate(const Spline& spline, float roadWidth, int segmentsPerCurve)
{
    m_vertices.clear();
    m_indices.clear();
    // 既存のポイントを取得
    std::vector<DirectX::XMFLOAT3> pts = spline.GetPoints();
    // 点が2つ未満なら道は作れない
    if (pts.size() < 2) return;

    pts.insert(pts.begin(), pts.front());
    pts.push_back(pts.back());

    // 内部計算用の関数
    auto GetCatmullRomPos = [&](int p0, int p1, int p2, int p3, float t) -> DirectX::XMFLOAT3 {
        float t2 = t * t;
        float t3 = t2 * t;
        DirectX::XMFLOAT3 res;
        res.x = 0.5f * ((2.0f * pts[p1].x) + (-pts[p0].x + pts[p2].x) * t + (2.0f * pts[p0].x - 5.0f * pts[p1].x + 4.0f * pts[p2].x - pts[p3].x) * t2 + (-pts[p0].x + 3.0f * pts[p1].x - 3.0f * pts[p2].x + pts[p3].x) * t3);
        res.y = 0.5f * ((2.0f * pts[p1].y) + (-pts[p0].y + pts[p2].y) * t + (2.0f * pts[p0].y - 5.0f * pts[p1].y + 4.0f * pts[p2].y - pts[p3].y) * t2 + (-pts[p0].y + 3.0f * pts[p1].y - 3.0f * pts[p2].y + pts[p3].y) * t3);
        res.z = 0.5f * ((2.0f * pts[p1].z) + (-pts[p0].z + pts[p2].z) * t + (2.0f * pts[p0].z - 5.0f * pts[p1].z + 4.0f * pts[p2].z - pts[p3].z) * t2 + (-pts[p0].z + 3.0f * pts[p1].z - 3.0f * pts[p2].z + pts[p3].z) * t3);
        return res;
    };

    // 進行方向（接線ベクトル）を正確な微分方程式で計算する関数
    auto GetTangent = [&](int p0, int p1, int p2, int p3, float t) -> DirectX::XMFLOAT3 {
        float t2 = t * t;
        DirectX::XMFLOAT3 res;
        res.x = 0.5f * ((-pts[p0].x + pts[p2].x) + 2.0f * (2.0f * pts[p0].x - 5.0f * pts[p1].x + 4.0f * pts[p2].x - pts[p3].x) * t + 3.0f * (-pts[p0].x + 3.0f * pts[p1].x - 3.0f * pts[p2].x + pts[p3].x) * t2);
        res.y = 0.5f * ((-pts[p0].y + pts[p2].y) + 2.0f * (2.0f * pts[p0].y - 5.0f * pts[p1].y + 4.0f * pts[p2].y - pts[p3].y) * t + 3.0f * (-pts[p0].y + 3.0f * pts[p1].y - 3.0f * pts[p2].y + pts[p3].y) * t2);
        res.z = 0.5f * ((-pts[p0].z + pts[p2].z) + 2.0f * (2.0f * pts[p0].z - 5.0f * pts[p1].z + 4.0f * pts[p2].z - pts[p3].z) * t + 3.0f * (-pts[p0].z + 3.0f * pts[p1].z - 3.0f * pts[p2].z + pts[p3].z) * t2);
        return res;
    };

    float halfWidth = roadWidth * 0.5f;

    // 距離ベースのテクスチャUV計算用変数
    float accumulatedDistance = 0.0f; // スタート地点からの「実際の道のり（距離）」
    DirectX::XMFLOAT3 lastPos = GetCatmullRomPos(0, 1, 2, 3, 0.0f); // 1つ前の座標

    // テクスチャが1周する距離
    float textureRepeatLength = roadWidth;

    for (size_t i = 1; i < pts.size() - 2; ++i)
    {
        for (int j = 0; j <= segmentsPerCurve; ++j)
        {
            if (j == segmentsPerCurve && i != pts.size() - 3) continue;

            float t = (float)j / segmentsPerCurve;
            DirectX::XMFLOAT3 currentPos = GetCatmullRomPos(i - 1, i, i + 1, i + 2, t);

            // 前回位置からの距離を測って、合計距離に足す
            DirectX::XMVECTOR vLast = DirectX::XMLoadFloat3(&lastPos);
            DirectX::XMVECTOR vCurr = DirectX::XMLoadFloat3(&currentPos);
            float dist = DirectX::XMVectorGetX(DirectX::XMVector3Length(DirectX::XMVectorSubtract(vCurr, vLast)));

            accumulatedDistance += dist; // 距離を蓄積
            lastPos = currentPos;        // 過去の座標を更新

            // 実際の距離を基準にしてUVのUを決める
            float currentU = accumulatedDistance / textureRepeatLength;

            DirectX::XMFLOAT3 tangent = GetTangent(i - 1, i, i + 1, i + 2, t);
            DirectX::XMVECTOR vForward = DirectX::XMVector3Normalize(DirectX::XMLoadFloat3(&tangent));

            if (DirectX::XMVector3Equal(vForward, DirectX::XMVectorZero()) || DirectX::XMVector3IsNaN(vForward)) {
                vForward = DirectX::XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f);
            }

            DirectX::XMVECTOR vUp = DirectX::XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f);
            DirectX::XMVECTOR vRight = DirectX::XMVector3Cross(vUp, vForward);

            if (DirectX::XMVector3Equal(vRight, DirectX::XMVectorZero()) || DirectX::XMVector3IsNaN(vRight)) {
                vRight = DirectX::XMVectorSet(1.0f, 0.0f, 0.0f, 0.0f);
            }
            vRight = DirectX::XMVector3Normalize(vRight);

            DirectX::XMVECTOR vNormal = DirectX::XMVector3Normalize(DirectX::XMVector3Cross(vForward, vRight));
            DirectX::XMFLOAT3 normal;
            DirectX::XMStoreFloat3(&normal, vNormal);

            // 左頂点
            DirectX::XMVECTOR vLeft = DirectX::XMVectorSubtract(vCurr, DirectX::XMVectorScale(vRight, halfWidth));
            RoadVertex leftVert;
            DirectX::XMStoreFloat3(&leftVert.pos, vLeft);
            leftVert.normal = normal;
            leftVert.uv = { currentU, 0.0f }; // Uに距離を入れる
            m_vertices.push_back(leftVert);

            // 右頂点
            DirectX::XMVECTOR vRightEdge = DirectX::XMVectorAdd(vCurr, DirectX::XMVectorScale(vRight, halfWidth));
            RoadVertex rightVert;
            DirectX::XMStoreFloat3(&rightVert.pos, vRightEdge);
            rightVert.normal = normal;
            rightVert.uv = { currentU, 1.0f }; // Uに距離を入れる
            m_vertices.push_back(rightVert);
        }
    }

    // インデックス（三角形）の生成
    int totalPairs = m_vertices.size() / 2;
    for (int i = 0; i < totalPairs - 1; ++i)
    {
        int bottomLeft = i * 2;
        int bottomRight = i * 2 + 1;
        int topLeft = (i + 1) * 2;
        int topRight = (i + 1) * 2 + 1;

        // 1つ目の三角形 (左下 -> 左上 -> 右下)
        m_indices.push_back(bottomLeft);
        m_indices.push_back(topLeft);
        m_indices.push_back(bottomRight);

        // 2つ目の三角形 (右下 -> 左上 -> 右上)
        m_indices.push_back(bottomRight);
        m_indices.push_back(topLeft);
        m_indices.push_back(topRight);
    }
}