/**
 * @file BrakeLamp.h
 * @brief 車1台のブレーキランプ（サイドブレーキを引いている間、後ろの左右が光る）
 * @details
 * 点いているかどうかは、動かす部品が渡すサイドブレーキの状態だけで決まる。
 * 操作はもともと送っているので、他車・bot・リプレイも、通信を増やさずに同じように光る。
 * 描くことは知らない。光の板を out に足すだけ
 */
#pragma once
#include "Engine/Graphics/Effect/GlowQuad.h"
#include "Engine/Utility/TransformData.h"

#include <DirectXMath.h>
#include <vector>

class BrakeLamp
{
public:
    static constexpr float FADE_OUT_SEC = 0.1f; ///< 離してから消えるまで（秒）

    /// @brief 明るさを進める（引いた瞬間に点き、離すとすぐに消えていく）
    void Update(float dt, bool isOn);

    /// @brief 今の明るさ（0〜1）
    float GetBrightness() const { return m_brightness; }

    /**
     * @brief 光の板を作る（消えている時と、前から見ている時は何も足さない）
     * @param pose 車全体の姿勢
     * @param bodyOffsetY 車の中での車体の高さ（ランプは車体に付いているので、一緒に動く）
     * @param cameraPos カメラの位置（真後ろから見るほど明るい）
     * @param alpha 車の不透明度（薄く描く車は、光も弱くする）
     * @param out 作った板を足す先
     */
    void Emit(const TransformData& pose, float bodyOffsetY, const DirectX::XMFLOAT3& cameraPos,
        float alpha, std::vector<GlowQuad>& out) const;

private:
    float m_brightness = 0.0f;
};
