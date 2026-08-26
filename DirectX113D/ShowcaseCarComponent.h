#pragma once
#include "Component.h"
#include "TransformData.h"
#include "GameObject.h"
#include <DirectXMath.h>
#include <vector>

// 組み立てるパーツの情報をまとめる構造体
struct ShowcasePart
{
    GameObject* obj;
    TransformData localTransform;
};

/**
 * @class ShowcaseCarComponent
 * @brief 展示用の車を自動で回転させ、各パーツの座標を同期するコンポーネント
 */
class ShowcaseCarComponent : public Component
{
private:
    float m_carRotation = 0.0f;        ///< 現在の回転角度
    float m_spinSpeed = 0.3f;          ///< 1フレームあたりの回転速度
    TransformData m_allOffset;
    std::vector<ShowcasePart> m_parts; ///< 組み立てるパーツのリスト

    void ApplyTransform(const ShowcasePart& part);

public:
    void Setup(const TransformData& allOffset);
    void AddPart(GameObject* obj, const TransformData& localTransform);

    // 演出用に回転速度を外から変えられるようにする
    void SetSpinSpeed(float speed) { m_spinSpeed = speed; }
    float GetSpinSpeed() const { return m_spinSpeed; }

    void Update() override;
};