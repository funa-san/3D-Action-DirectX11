/**
 * @file CarModelComponent.h
 * @brief 車の見た目（車体と4つのタイヤ）を描くコンポーネント
 * @details
 * どの車にも付けられる。姿勢と速さは、同じ GameObject に付いた「動かす部品」（ICarMotionSource）から読む。
 * 自車・他車・展示の車で違うのは動かす部品だけなので、見た目のコードはこの1つにまとまる。
 */
#pragma once
#include "Engine/Object/Component.h"
#include "Game/Car/BrakeLamp.h"
#include "Game/Car/CarMotion.h"
#include "Game/Car/CarPartsTransforms.h"
#include "Game/Car/CarWheelAnimator.h"

#include <vector>

class ModelType;

class CarModelComponent : public Component
{
private:
    ModelType* m_bodyModel = nullptr;           ///< 車体のモデル
    ModelType* m_wheelModel = nullptr;          ///< タイヤのモデル（4つで共有）
    CarPartsTransforms m_parts;                 ///< 車体と各タイヤの、車の中での姿勢
    CarWheelAnimator m_animator;                ///< タイヤの回転とハンドルの角度
    BrakeLamp m_brakeLamp;                      ///< サイドブレーキ中に光るランプ
    std::vector<GlowQuad> m_glows;              ///< このフレームの光の板（毎フレーム使い回す）
    const ICarMotionSource* m_motion = nullptr; ///< 同じ GameObject に付いている、動かす部品
    float m_alpha = 1.0f;                       ///< 不透明度

    /**
     * @brief 動かす部品を探す（見つかったら覚えておく）
     * @details 付けた順番に関係なく見つけられるよう、最初に必要になった時に探す
     * @return 見つからなければ nullptr
     */
    const ICarMotionSource* FindMotionSource();

public:
    /**
     * @param bodyModel 車体のモデル
     * @param wheelModel タイヤのモデル
     * @param parts 車体と各タイヤの、車の中での姿勢
     */
    CarModelComponent(ModelType* bodyModel, ModelType* wheelModel, const CarPartsTransforms& parts);

    /// @brief パーツの姿勢を差し替える（デバッグUIで調整した時など）
    void SetParts(const CarPartsTransforms& parts) { m_parts = parts; }

    /// @brief 車の中での車体の高さ（ランプの光を、DrawPose で描いた車に合わせて出す時に使う）
    float GetBodyOffsetY() const { return m_parts.body.posY; }

    /// @brief 不透明度を変える（ゴールした他車を薄くする時など）
    void SetAlpha(float alpha) { m_alpha = alpha; }

    /// @brief タイヤの回転とハンドルの角度を進め、描く姿勢を GameObject の位置と向きにも写す
    void Update(float dt) override;

    /// @brief 動かす部品が決めた姿勢で描く（ランプの光は GlowRenderer に足し、シーンが後でまとめて描く）
    void Draw(ID3D11DeviceContext* context, DirectX::XMMATRIX view, DirectX::XMMATRIX proj) override;

    /**
     * @brief 指定した姿勢で描く（届いたままの位置にゴーストを描く時など）
     * @param context DirectX のデバイスコンテキスト
     * @param view カメラのビュー行列
     * @param proj カメラのプロジェクション行列
     * @param pose 車体全体の姿勢
     * @param alpha 不透明度
     */
    void DrawPose(ID3D11DeviceContext* context, DirectX::XMMATRIX view, DirectX::XMMATRIX proj,
        const TransformData& pose, float alpha) const;
};
