#include "Game/UI/NameTagHud.h"

// 札を出す位置と大きさだけを決める関数（描画を知らない。テストからはこのファイルだけで使える）

std::optional<DirectX::XMFLOAT2> NameTagHud::ProjectToHud(const DirectX::XMFLOAT3& world, DirectX::FXMMATRIX viewProj)
{
    using namespace DirectX;
    const XMVECTOR clip = XMVector4Transform(XMVectorSet(world.x, world.y, world.z, 1.0f), viewProj);
    const float w = XMVectorGetW(clip);
    if (w <= 1.0e-3f) return std::nullopt; // カメラの後ろ

    const float ndcX = XMVectorGetX(clip) / w;
    const float ndcY = XMVectorGetY(clip) / w;
    constexpr float MARGIN = 1.1f; // 札は車より上に出るので、少しはみ出していても出す
    if (ndcX < -MARGIN || ndcX > MARGIN || ndcY < -MARGIN || ndcY > MARGIN) return std::nullopt;

    return XMFLOAT2{ (ndcX + 1.0f) * 0.5f * HUD_WIDTH, (1.0f - ndcY) * 0.5f * HUD_HEIGHT };
}

float NameTagHud::ScaleForDistance(float distance)
{
    if (distance <= NEAR_DISTANCE) return 1.0f;
    const float scale = NEAR_DISTANCE / distance;
    return (scale < MIN_SCALE) ? MIN_SCALE : scale;
}
