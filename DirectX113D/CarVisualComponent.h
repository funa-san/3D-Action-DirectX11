#pragma once
#include "Component.h"
#include "TransformData.h"
#include "CarController.h"
#include "GameObject.h"

#include <DirectXMath.h>
#include <string>
#include <map>
#include <memory>

class GameObject;

/**
 * @class CarVisualComponent
 * @brief 車両の見た目（タイヤの回転、ステアリングなど）の行列計算を担当するコンポーネント
 * @details
 * アニメーション値（スピン量やステアリング角度）とベースとなるTransformDataを元に、
 * 車体および各タイヤのローカル行列とワールド行列を合成し、GameObjectに適用します。
 */
class CarVisualComponent : public Component
{
private:
    TransformData* m_pAllOffset = nullptr;                         // 全体のオフセット（位置・回転・スケール）へのポインタ
    std::map<std::string, TransformData>* m_pTransforms = nullptr; // 各パーツの初期Transform情報のリストへのポインタ
    std::shared_ptr<CarController> m_carController;                // アニメーション情報を取得するためのコントローラー

    std::map<std::string, GameObject*> m_targets;                  // 行列計算を適用する対象のGameObjectのリスト

    /**
     * @brief 指定されたパーツの行列計算を行い、GameObjectの座標・回転・スケールを更新する
     * @param name パーツ名（"Car", "Wheel_FL"など）
     * @param obj 対象となるGameObjectのポインタ
     */
    void ApplyTransform(const std::string& name, GameObject* obj);

public:
    /**
     * @brief コンポーネントの初期化
     * @param allOffset 車両全体のオフセット情報へのポインタ
     * @param transforms 各パーツのベースとなるTransform情報群へのポインタ
     * @param controller タイヤのスピン量などを取得するためのCarController
     */
    void SetupVisuals(TransformData* allOffset, std::map<std::string, TransformData>* transforms, std::shared_ptr<CarController> controller);

    /**
     * @brief 行列計算の適用対象となるGameObjectを登録する
     * @param name パーツの識別名
     * @param obj 登録するGameObjectのポインタ
     */
    void AddTarget(const std::string& name, GameObject* obj);

    /**
     * @brief 登録されたすべてのパーツに対して行列計算と姿勢の更新を行う
     */
    void Update() override;
};