#pragma once
#include "Engine/Graphics/Model/Vertex.h"
#include "Game/Stage/Spline.h"
#include <vector>
#include <d3d11.h>

// 道の頂点（描画の頂点と同じ形なので、そのまま Model に渡せる）
using RoadVertex = MyEngine::Vertex;

class RoadMeshGenerator
{
private:
    std::vector<RoadVertex> m_vertices;
    std::vector<UINT> m_indices;

	// 縁石用の頂点とインデックス
    std::vector<RoadVertex> m_kerbVertices;
    std::vector<UINT> m_kerbIndices;

	// 道の中心点のリスト
    std::vector<DirectX::XMFLOAT3> m_centerPoints;
public:
    void Generate(const Spline& spline, float roadWidth, float kerbWidth, int segmentsPerCurve);

    const std::vector<RoadVertex>& GetVertices() const { return m_vertices; }
    const std::vector<UINT>& GetIndices() const { return m_indices; }

	// 縁石用の頂点とインデックスを取得する関数
    const std::vector<RoadVertex>& GetKerbVertices() const { return m_kerbVertices; }
    const std::vector<UINT>& GetKerbIndices() const { return m_kerbIndices; }

	const std::vector<DirectX::XMFLOAT3>& GetCenterPoints() const { return m_centerPoints; }
};