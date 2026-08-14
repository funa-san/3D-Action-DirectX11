#pragma once
#include <d3d11.h>
#include <memory>
#include "Sprite2D.h"

/**
 * @class SpeedometerUI
 * @brief スピードメーターの表示と桁計算を専門に管理するUIクラス
 * @details
 * GameSceneからUI画像の仕様などをカプセル化し、
 * 単一責任の原則を満たすために設計されています。
 */
class SpeedometerUI
{
private:
    std::unique_ptr<Sprite2D> m_digits[3]; /// 3桁分のスプライト

public:
    SpeedometerUI() = default;
    ~SpeedometerUI() = default;

    /**
     * @brief スピードメーターの初期化と配置
     * @param device DirectX11デバイス
     * @param startX 最初の桁（百の位）のX座標
     * @param startY Y座標
     * @param scale 画像のスケール
     * @param spacing 数字同士の間隔（ピクセル）
     */
    void Init(ID3D11Device* device, float startX, float startY, float scale, float spacing);

    /**
     * @brief 速度を渡し、内部のUV座標（表示する数字）を更新する
     * @param speedKmH 現在の時速（0〜220の範囲で自動カンスト処理されます）
     */
    void UpdateSpeed(int speedKmH);

    /**
     * @brief スピードメーターを描画する
     * @note SpriteManager::Instance().Begin() と End() の間で呼んでください。
     */
    void Draw();
};