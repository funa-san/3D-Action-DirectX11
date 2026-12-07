/**
 * @file TireMarkEmitter.h
 * @brief 車1台がドリフト中に付けるタイヤ痕を作る
 * @details
 * 車の姿勢と速さ（CarMotionState）だけから決めるので、自車・他車・bot に同じものを使える。
 * 他車の痕のために通信は増やさない（デッドレコニングで求めた他車の動きから、同じ計算で作る）。
 * 描くことは知らない。作った区切りを out に足すだけ
 */
#pragma once
#include "Engine/Graphics/Effect/TireMarkSegment.h"
#include "Game/Car/CarMotion.h"
#include "Game/Car/CarPartsTransforms.h"

#include <DirectXMath.h>
#include <array>
#include <vector>

class TireMarkEmitter
{
public:
    /**
     * @brief 車の今の状態から、新しく付いた痕を作る（毎フレーム、描く姿勢が決まった後に呼ぶ）
     * @param motion 描いている車の姿勢と速さ
     * @param parts 車の中でのタイヤの位置
     * @param canMark 痕が付く場所か（道の外・見えていない車は false）
     * @param width 痕の幅
     * @param out 作った区切りを足す先
     */
    void Update(const CarMotionState& motion, const CarPartsTransforms& parts, bool canMark,
        float width, std::vector<TireMarkSegment>& out);

    /**
     * @brief ドリフトの強さ（0 ならドリフトしていない。大きく滑るほど 1 に近い）
     * @details 横滑りの速さが CarPhysics::SLIDE_THRESHOLD を超えたらドリフト（タイヤスモークと同じ決め方）
     */
    static float GetDriftStrength(const CarMotionState& motion);

private:
    static constexpr float MIN_LENGTH = 30.0f;       ///< 区切り1つの最低の長さ（短すぎる区切りで溢れないように）
    static constexpr float MAX_LENGTH = 400.0f;      ///< これより離れたら瞬間移動とみなし、つながない
    static constexpr float HEIGHT_OFFSET = 2.5f;     ///< 車の高さからの浮かせ方（地面と重ならず、オイルより下）
    static constexpr float MIN_STRENGTH = 0.35f;     ///< 滑り始めの濃さ
    static constexpr float FULL_SLIDE_SPEED = 15.0f; ///< しきい値をこれだけ超えたら一番濃い

    /// @brief 後輪1つが付けている途中の帯
    struct Trail
    {
        bool isActive = false;         ///< 帯を付けている途中か
        bool hasEdge = false;          ///< 左右の端が決まったか（2点目で向きが分かってから）
        DirectX::XMFLOAT3 center = {}; ///< 最後の点
        DirectX::XMFLOAT3 left = {};   ///< 最後の点の左端
        DirectX::XMFLOAT3 right = {};  ///< 最後の点の右端
        float strength = 0.0f;         ///< 最後の点の濃さ
    };

    std::array<Trail, 2> m_trails; ///< 左後輪・右後輪

    static void UpdateTrail(Trail& trail, const DirectX::XMFLOAT3& wheelPos, float strength,
        float width, std::vector<TireMarkSegment>& out);
};
