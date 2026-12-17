/**
 * @file NameTagHud.h
 * @brief 他車の上に出す「何P と名前」の札（遠くの車でも、誰がどれか分かるように）
 * @details
 * 札の中身は P の札（順位表と同じ画像）と名前（この PC の人は YOU、bot は BOT 1 など。ほかの PC の人は P の札だけ）。
 * 車の位置から画面の位置を求めるのは描く側（GameScene）で、ここは渡された位置に描くだけ。
 * 位置を求める計算（ProjectToHud）は、テストできるようにここに置く
 */
#pragma once
#include "Game/UI/HudPainter.h"

#include <DirectXMath.h>
#include <optional>
#include <vector>

/// @brief 札1枚
struct CarNameTag
{
    float x = 0.0f;      ///< 札の下の真ん中（1280x720 の画面の座標）
    float y = 0.0f;
    float scale = 1.0f;  ///< 大きさ（遠い車ほど小さく）
    int slot = 0;        ///< 何Pか（0〜3）
    bool isYou = false;  ///< この PC で遊んでいる人か（YOU と出す）
    int botNumber = 0;   ///< bot の番号（0 なら bot ではない）
};

class NameTagHud
{
public:
    static constexpr float HUD_WIDTH = 1280.0f;  ///< UI の画面の大きさ（カメラも同じ縦横比で作ってある）
    static constexpr float HUD_HEIGHT = 720.0f;
    static constexpr float NEAR_DISTANCE = 600.0f; ///< これより近い車は札をいちばん大きく出す
    static constexpr float MIN_SCALE = 0.55f;      ///< 遠い車の札の大きさの下限（小さすぎると読めない）

    /**
     * @brief 世界の位置を、UI の画面の位置へ移す
     * @param world 世界の位置
     * @param viewProj ビュー行列 × 射影行列
     * @return 画面の位置（カメラの後ろ・画面の外なら nullopt）
     */
    static std::optional<DirectX::XMFLOAT2> ProjectToHud(const DirectX::XMFLOAT3& world, DirectX::FXMMATRIX viewProj)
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

    /// @brief カメラからの距離から、札の大きさを決める（近いほど大きく、下限あり）
    static float ScaleForDistance(float distance)
    {
        if (distance <= NEAR_DISTANCE) return 1.0f;
        const float scale = NEAR_DISTANCE / distance;
        return (scale < MIN_SCALE) ? MIN_SCALE : scale;
    }

    /// @brief 出す札を決める（毎フレーム。出さない時は空にする）
    void SetTags(std::vector<CarNameTag> tags) { m_tags = std::move(tags); }

    /// @brief 描く（遠い札から描いて、近い札を上に重ねる）
    void Draw(HudPainter& painter) const;

private:
    std::vector<CarNameTag> m_tags;
};
