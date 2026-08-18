/**
 * @file TestRotateComponent.h
 * @brief アタッチされたゲームオブジェクトを毎フレーム回転させるコンポーネント
 * @details コンポーネント指向の動作確認や、デバッグ用の回転オブジェクト（アイテム等）に使用します。
 */
#pragma once
#include "Component.h"

class GameObject;

class TestRotateComponent : public Component
{
private:
    float m_rotSpeedY = 0.01f; ///< Y軸の回転速度（ラジアン/フレーム）

public:
    /**
     * @brief 毎フレーム親オブジェクトのY軸を回転させる
     */
    void Update() override;

    /**
     * @brief 回転速度を外部から設定する
     * @param speed 新しい回転速度（ラジアン単位）
     */
    void SetRotateSpeedY(float speed) { m_rotSpeedY = speed; }
};