#include "Game/Item/OilRenderer.h"
#include "ItemRules.h"
#include "Game/Stage/RoadMeshGenerator.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace
{
    constexpr const char* OIL_TEXTURE_PATH = "Asset/Texture/Oil.png";
    constexpr float PI = 3.14159265f;

    /// @brief 経過時間の割合（0〜1）
    float Progress(uint32_t fromMs, uint32_t toMs, uint32_t nowMs)
    {
        const float lengthMs = static_cast<float>((std::max)(static_cast<int32_t>(toMs - fromMs), 1));
        return std::clamp(static_cast<float>(static_cast<int32_t>(nowMs - fromMs)) / lengthMs, 0.0f, 1.0f);
    }
}

bool OilRenderer::Init(ID3D11Device* device)
{
    // 半径 1 の、上を向いた平たい円（大きさは描く時に OIL_RADIUS 倍する）
    std::vector<RoadVertex> vertices;
    std::vector<UINT> indices;

    RoadVertex center;
    center.pos = { 0.0f, 0.0f, 0.0f };
    center.normal = { 0.0f, 1.0f, 0.0f };
    center.uv = { 0.5f, 0.5f };
    vertices.push_back(center);

    for (int i = 0; i <= DISC_SEGMENTS; ++i)
    {
        const float angle = 2.0f * PI * static_cast<float>(i) / static_cast<float>(DISC_SEGMENTS);
        RoadVertex v;
        v.pos = { std::cos(angle), 0.0f, std::sin(angle) };
        v.normal = { 0.0f, 1.0f, 0.0f };
        v.uv = { 0.5f + 0.5f * std::cos(angle), 0.5f - 0.5f * std::sin(angle) };
        vertices.push_back(v);
    }

    // 上から見て時計回り（D3D11 の既定の表面。ItemBoxField の上の面と同じ向き）
    for (int i = 0; i < DISC_SEGMENTS; ++i)
    {
        const UINT ring = static_cast<UINT>(1 + i);
        indices.insert(indices.end(), { 0u, ring + 1, ring });
    }

    m_model = std::make_unique<Model>();
    return m_model->CreateFromDynamicMesh(device, vertices, indices, OIL_TEXTURE_PATH);
}

void OilRenderer::Draw(ID3D11DeviceContext* context, DirectX::XMMATRIX view, DirectX::XMMATRIX proj,
    const OilSpots& spots, uint32_t nowLocalMs) const
{
    if (!m_model) return;

    for (const OilSpot& spot : spots.GetSpots())
    {
        // 落ちて広がる：出てから効き始めるまでに、小さな円から本当の大きさへ（効き始めた時には、踏む大きさになっている）
        const float spread = Progress(spot.appearLocalMs, spot.activeLocalMs, nowLocalMs);
        const float eased = 1.0f - (1.0f - spread) * (1.0f - spread) * (1.0f - spread);
        const float radius = OIL_RADIUS * (START_SCALE + (1.0f - START_SCALE) * eased);

        // 消える前は薄くなっていく
        const float remainMs = static_cast<float>(static_cast<int32_t>(spot.expireLocalMs - nowLocalMs));
        const float alpha = DRAW_ALPHA * std::clamp(remainMs / static_cast<float>(FADE_MS), 0.0f, 1.0f);
        if (alpha <= 0.0f) continue;

        const DirectX::XMMATRIX world = DirectX::XMMatrixScaling(radius, 1.0f, radius)
            * DirectX::XMMatrixTranslation(spot.pos.x, spot.pos.y + FLOOR_OFFSET, spot.pos.z);
        m_model->Draw(context, world, view, proj, { 1.0f, 1.0f }, alpha);
    }
}
