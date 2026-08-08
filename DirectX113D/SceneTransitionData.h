#pragma once
#include <memory>
#include <map>
#include <string>
#include <DirectXMath.h>

#include "GameObject.h"
#include "CameraComponent.h"
#include "SkyBox.h"
#include "StageManager.h"
#include "TransformData.h"

/**
 * @struct TitleToLobbyData
 * @brief タイトルシーンからロビーシーンへ引き継ぐ3Dアセットデータをまとめた構造体（DTO）
 * @details
 * シーン遷移時にロード画面を挟まない「シームレス遷移」を実現するため、
 * 生成済みの3Dモデルやカメラ、姿勢データなどの所有権をまとめて次シーンへ渡す用途で使用します。
 */
struct TitleToLobbyData
{
    std::unique_ptr<GameObject> cameraObject;       // カメラ本体のゲームオブジェクト
    std::shared_ptr<CameraComponent> cameraComp;    // カメラコンポーネント（行列計算用）

    std::unique_ptr<SkyBox> skyBox;                 // 背景（天球）モデル
    std::unique_ptr<StageManager> stageManager;     // ステージ（地形）管理クラス

    std::unique_ptr<GameObject> titleCar;           // 車体の3Dモデル
    std::unique_ptr<GameObject> wheelFL;            // 左前輪の3Dモデル
    std::unique_ptr<GameObject> wheelFR;            // 右前輪の3Dモデル
    std::unique_ptr<GameObject> wheelRL;            // 左後輪の3Dモデル
    std::unique_ptr<GameObject> wheelRR;            // 右後輪の3Dモデル

    std::map<std::string, TransformData> objectTransforms; // JSONから読み込んだ各パーツのローカル座標データ
    TransformData allOffset;                        // 車両全体を動かすためのオフセット座標データ
    float carRotation = 0.0f;                       // シーン遷移時点での車の回転角度（Y軸）
};