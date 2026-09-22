/**
 * @file CarVisualComponent.h
 * @brief 車両の見た目（タイヤの回転、ステアリング等）の行列合成を担当するコンポーネント
 * @details 物理演算とは独立して動作し、親の速度情報をもとに自然なアニメーションを生成します。
 */
#pragma once
#include "Component.h"
#include "TransformData.h"
#include "CarController.h"
#include "GameObject.h"
#include "CarWheelAnimator.h"

#include <DirectXMath.h>
#include <vector>
#include <memory>

class GameObject;

enum class CarPartType
{
    Body, WheelFL, WheelFR, WheelRL, WheelRR
};

struct VisualTarget
{
    CarPartType type;
    GameObject* obj;
    TransformData* localTransform;
};

class CarVisualComponent : public Component
{
private:
    // 車輪のアニメーション計算はNetworkCarと共通のクラスに任せる
    CarWheelAnimator m_animator;

    TransformData* m_pAllOffset = nullptr;
    std::shared_ptr<CarController> m_carController;
    std::vector<VisualTarget> m_targets;

    /**
     * @brief 個別パーツのローカル行列と車体全体のワールド行列を合成し、GameObjectに適用する
     * @param target 更新対象のパーツ情報
     */
    void ApplyTransform(const VisualTarget& target);

public:
    /**
     * @brief コンポーネントの初期セットアップを行う
     * @param allOffset 車両全体のオフセット座標へのポインタ
     * @param controller 速度や入力状態を参照するためのコントローラー
     */
    void SetupVisuals(TransformData* allOffset, std::shared_ptr<CarController> controller);

    /**
     * @brief アニメーションを適用するパーツ（GameObject）を登録する
     * @param type パーツの種類（車体か、どのタイヤか）
     * @param obj 適用対象のGameObject
     * @param localTransform パーツのローカル座標データ
     */
    void AddTarget(CarPartType type, GameObject* obj, TransformData* localTransform);

    void Update() override;
};