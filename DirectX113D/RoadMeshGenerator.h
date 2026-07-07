#pragma once
#include "Spline.h"
#include <vector>
#include <d3d11.h>

// 道用の頂点構造体
struct RoadVertex {
    DirectX::XMFLOAT3 pos;
    DirectX::XMFLOAT3 normal;
    DirectX::XMFLOAT2 uv;
};

class RoadMeshGenerator
{
private:
    std::vector<RoadVertex> m_vertices;
    std::vector<UINT> m_indices;

public:
    void Generate(const Spline& spline, float roadWidth, int segmentsPerCurve);

    const std::vector<RoadVertex>& GetVertices() const { return m_vertices; }
    const std::vector<UINT>& GetIndices() const { return m_indices; }
};