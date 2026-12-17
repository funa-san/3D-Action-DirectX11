#include "Game/Car/BrakeLamp.h"

#include <algorithm>

using namespace DirectX;

namespace
{
    /// @brief 光の板1枚の、車の中での置き方（右側だけ。左は x を反転する）
    struct LampPart
    {
        XMFLOAT3 pos;    ///< 位置（車の後ろが +z）
        float halfWidth;
        float halfHeight;
        XMFLOAT3 color;
    };

    // 位置は Carbody のモデルから測った（片側に丸いランプが2つ並んでいる）。バンパーが z=190 まで出ている
    // 車体も赤いので、芯は白に近い赤にして目立たせる
    constexpr LampPart PARTS[] = {
        { { 47.0f, 50.0f, 187.0f }, 8.0f, 8.0f, { 8.0f, 1.6f, 1.0f } },   // 内側のランプ
        { { 57.0f, 50.0f, 187.0f }, 8.0f, 8.0f, { 8.0f, 1.6f, 1.0f } },   // 外側のランプ
        { { 52.0f, 50.0f, 192.0f }, 32.0f, 22.0f, { 1.6f, 0.06f, 0.03f } }, // 周りのにじみ
    };
}

void BrakeLamp::Update(float dt, bool isOn)
{
    m_brightness = isOn ? 1.0f : (std::max)(0.0f, m_brightness - dt / FADE_OUT_SEC);
}

void BrakeLamp::Emit(const TransformData& pose, float bodyOffsetY, const XMFLOAT3& cameraPos,
    float alpha, std::vector<GlowQuad>& out) const
{
    if (m_brightness <= 0.0f) return;

    const XMMATRIX world =
        XMMatrixScaling(pose.scale, pose.scale, pose.scale) *
        XMMatrixRotationRollPitchYaw(XMConvertToRadians(pose.rotX), XMConvertToRadians(pose.rotY), XMConvertToRadians(pose.rotZ)) *
        XMMatrixTranslation(pose.posX, pose.posY, pose.posZ);
    const XMVECTOR backward = XMVector3Normalize(world.r[2]);

    for (const LampPart& part : PARTS)
    {
        for (const float side : { 1.0f, -1.0f })
        {
            const XMVECTOR center = XMVector3TransformCoord(
                XMVectorSet(part.pos.x * side, part.pos.y + bodyOffsetY, part.pos.z, 1.0f), world);

            // ランプが向いている方から見るほど明るい（板なので、横から見た時に薄い板だと分からないように）
            const XMVECTOR toCamera = XMVector3Normalize(XMVectorSubtract(XMLoadFloat3(&cameraPos), center));
            const float facing = XMVectorGetX(XMVector3Dot(backward, toCamera));
            if (facing <= 0.0f) continue;

            const float strength = m_brightness * alpha * facing;

            GlowQuad quad;
            XMStoreFloat3(&quad.center, center);
            XMStoreFloat3(&quad.right, XMVectorScale(world.r[0], part.halfWidth));
            XMStoreFloat3(&quad.up, XMVectorScale(world.r[1], part.halfHeight));
            quad.color = { part.color.x * strength, part.color.y * strength, part.color.z * strength };
            out.push_back(quad);
        }
    }
}
