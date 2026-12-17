#include "Game/Debug/CollisionBoxOverlay.h"
#include "Game/RemoteCar/RemoteCarCollision.h"
#include "Engine/Graphics/ScreenLayout.h"

#include <imgui.h>
#include <array>
#include <optional>

namespace
{
    constexpr float FLOOR_OFFSET = 5.0f;         ///< 道に埋もれないよう、少し上に描く
    constexpr uint32_t HIT_SHOW_MS = 300;        ///< 当たった色を残す時間
    constexpr float LINE_THICKNESS = 2.0f;
    constexpr float NEAR_W = 1.0f;               ///< これより手前（カメラの後ろ）の点は描かない

    const ImU32 MY_COLOR = IM_COL32(80, 255, 80, 255);
    const ImU32 OTHER_COLOR = IM_COL32(80, 200, 255, 255);
    const ImU32 HIT_COLOR = IM_COL32(255, 60, 60, 255);

    /// @brief ワールドの点を、ゲーム画面が出ている所の画素の位置に直す（カメラの後ろなら nullopt）
    std::optional<ImVec2> ToScreen(const DirectX::XMFLOAT3& world, const DirectX::XMMATRIX& viewProj, const ScreenLayout& layout)
    {
        const DirectX::XMVECTOR clip = DirectX::XMVector4Transform(
            DirectX::XMVectorSet(world.x, world.y, world.z, 1.0f), viewProj);
        const float w = DirectX::XMVectorGetW(clip);
        if (w < NEAR_W) return std::nullopt;

        const float ndcX = DirectX::XMVectorGetX(clip) / w;
        const float ndcY = DirectX::XMVectorGetY(clip) / w;
        return ImVec2(
            layout.offsetX + (ndcX * 0.5f + 0.5f) * layout.width,
            layout.offsetY + (0.5f - ndcY * 0.5f) * layout.height);
    }

    /// @brief 上から見た箱の4つの角を、高さ y の所に線で結ぶ
    void DrawBox(ImDrawList* list, const OBB2D& box, float y, ImU32 color,
        const DirectX::XMMATRIX& viewProj, const ScreenLayout& layout)
    {
        // 右の向き × 幅の半分、前の向き × 長さの半分を足し引きして、4つの角を回る順に求める
        const float signs[4][2] = { { 1, 1 }, { -1, 1 }, { -1, -1 }, { 1, -1 } };
        std::array<std::optional<ImVec2>, 4> corners;
        for (int i = 0; i < 4; ++i)
        {
            const float rx = box.axis[0].x * box.extents[0] * signs[i][0];
            const float rz = box.axis[0].y * box.extents[0] * signs[i][0];
            const float fx = box.axis[1].x * box.extents[1] * signs[i][1];
            const float fz = box.axis[1].y * box.extents[1] * signs[i][1];
            corners[i] = ToScreen({ box.center.x + rx + fx, y + FLOOR_OFFSET, box.center.y + rz + fz }, viewProj, layout);
        }

        for (int i = 0; i < 4; ++i)
        {
            const std::optional<ImVec2>& a = corners[i];
            const std::optional<ImVec2>& b = corners[(i + 1) % 4];
            if (a && b) list->AddLine(*a, *b, color, LINE_THICKNESS);
        }

        // 前の辺の真ん中から中心へ線を引いて、どちらが前か分かるようにする
        // （axis[1] は (sin, cos)。車のモデルはこの向きに後ろを向けているので、前はその逆）
        const std::optional<ImVec2> center = ToScreen({ box.center.x, y + FLOOR_OFFSET, box.center.y }, viewProj, layout);
        const std::optional<ImVec2> front = ToScreen({
            box.center.x - box.axis[1].x * box.extents[1], y + FLOOR_OFFSET,
            box.center.y - box.axis[1].y * box.extents[1] }, viewProj, layout);
        if (center && front) list->AddLine(*center, *front, color, LINE_THICKNESS);
    }
}

void CollisionBoxOverlay::Draw(const DirectX::XMMATRIX& view, const DirectX::XMMATRIX& proj, const ScreenLayout& layout, uint32_t nowMs)
{
    if (!RemoteCarCollision::GetTuning().isBoxVisible) return;

    const RemoteCarCollision::DebugBoxes& boxes = RemoteCarCollision::GetDebugBoxes();
    if (!boxes.hasMyBox) return;

    const DirectX::XMMATRIX viewProj = view * proj;
    ImDrawList* list = ImGui::GetBackgroundDrawList();

    // 自車は、少し前に当たっていたら赤くする（当たっている間はステップごとに変わるので、少し残す）
    const bool isRecentlyHit = boxes.hasHit && static_cast<int32_t>(nowMs - boxes.lastHitMs) < static_cast<int32_t>(HIT_SHOW_MS);
    DrawBox(list, boxes.myBox, boxes.myY, isRecentlyHit ? HIT_COLOR : MY_COLOR, viewProj, layout);

    for (const RemoteCarCollision::DebugBoxes::Other& other : boxes.others)
    {
        DrawBox(list, other.box, other.y, other.isHit ? HIT_COLOR : OTHER_COLOR, viewProj, layout);
    }
}
