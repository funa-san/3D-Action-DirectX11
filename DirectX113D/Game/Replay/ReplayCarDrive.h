/**
 * @file ReplayCarDrive.h
 * @brief 記録した自車の動きをなぞる部品（リプレイ用）
 * @details
 * 物理は回さない。記録した物理のステップの結果を、描く時刻の前後2つで補間するだけ
 * （ゲーム本編の自車の表示と同じ考え方。物理を回し直すと、浮動小数の誤差で記録とずれていくため）。
 * 見た目の部品（CarModelComponent）は、本編の自車・他車と同じものを使う。
 */
#pragma once
#include "Engine/Object/Component.h"
#include "Game/Car/CarMotion.h"
#include "Game/Replay/ReplayData.h"

#include <cstdint>
#include <vector>

class ReplayCarDrive : public Component, public ICarMotionSource
{
public:
    /**
     * @param frames 記録した自車（持ち主は呼び出し側。再生中は残しておく）
     * @param allScale 車全体の拡大率
     */
    ReplayCarDrive(const std::vector<ReplayCarFrame>& frames, float allScale);

    /**
     * @brief 描く時刻を決める（毎フレーム、見た目の部品の Update より前に呼ぶ）
     * @param displayMs 描く時刻（GOからのミリ秒）
     * @param playbackRate 再生の速さ（一時停止なら 0。タイヤの回転を合わせる）
     */
    void SetDisplayTime(int32_t displayMs, float playbackRate);

    /// @brief 描く時刻の姿勢・速さ・ハンドルの角度（同じ GameObject の見た目の部品が読む）
    CarMotionState GetMotionState() const override;

    /// @brief 描く時刻の記録（前後2つを補間したもの。一時停止中も速度は記録のまま）
    ReplayCarFrame GetDisplayedFrame() const;

private:
    const std::vector<ReplayCarFrame>& m_frames; ///< 記録した自車
    float m_allScale = 1.0f;
    int32_t m_displayMs = 0;     ///< 描く時刻
    float m_playbackRate = 1.0f; ///< 再生の速さ

    /// @brief 2つの記録の間を、割合で混ぜる（向きは近い方へ回す）
    static ReplayCarFrame Blend(const ReplayCarFrame& from, const ReplayCarFrame& to, float ratio);
};