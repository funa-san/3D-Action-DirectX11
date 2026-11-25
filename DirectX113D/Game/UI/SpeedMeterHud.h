/**
 * @file SpeedMeterHud.h
 * @brief 右下の丸いスピードメーター（文字盤・数字・km/h・針）
 * @details 針は車の速さへなめらかに追いつかせ、数字も針と同じ値から出す（針と数字が食い違わないように）
 */
#pragma once
#include "Game/UI/HudPainter.h"
#include "Game/UI/GameSceneUILayout.h"

#include <memory>

class SpeedMeterHud
{
public:
    static constexpr float SPEED_MAX_KMH = 220.0f; ///< 文字盤のいちばん上の目盛り（UpdateSpeed の上限と同じ）

    /// @brief 文字盤と針の画像を読み込む
    void Init(ID3D11Device* device);

    /// @brief 車の今の速さを受け取る（小数のまま。整数にすると針が 1km/h ごとに段々になる）
    void SetTargetSpeed(float speedKmH);

    /// @brief 針を目標の速さへ近づける（毎フレーム）
    void Update(float dt, const GameSceneUILayout& layout);

    /// @brief 描く
    void Draw(HudPainter& painter, const GameSceneUILayout& layout);

    bool IsPreviewActive() const { return m_isPreview; }          ///< エディタのプレビュー中か（レース外でもメーターを出す）
    void SetPreviewActive(bool isActive) { m_isPreview = isActive; }
    float& PreviewSpeed() { return m_previewKmH; }                ///< プレビューの速さ

private:
    std::unique_ptr<Sprite2D> m_dial;   ///< 文字盤（目盛りと数字。中央の「km/h」は消してある）
    std::unique_ptr<Sprite2D> m_needle; ///< 針（画像の中心が回る軸）

    int m_shownKmH = 0;         ///< 数字に出す速さ（針と同じ値を丸めたもの）
    float m_targetKmH = 0.0f;   ///< 車の今の速さ
    float m_needleKmH = 0.0f;   ///< 針が指している速さ（目標へなめらかに追いかける）
    bool m_isPreview = false;   ///< エディタのプレビュー中か
    float m_previewKmH = 120.0f;///< プレビューの速さ
};
