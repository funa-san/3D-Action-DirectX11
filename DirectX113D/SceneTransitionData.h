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
    // オブジェクトの所有権
    std::vector<std::unique_ptr<GameObject>> gameObjects;

    GameObject* cameraObject = nullptr;       
    GameObject* skyBoxObject = nullptr;     // 背景（天球）モデル
    GameObject* titleCar = nullptr;         // 車体の3Dモデル
    GameObject* wheelFL = nullptr;          // 左前輪の3Dモデル
    GameObject* wheelFR = nullptr;          // 右前輪の3Dモデル
    GameObject* wheelRL = nullptr;          // 左後輪の3Dモデル
    GameObject* wheelRR = nullptr;          // 右後輪の3Dモデル

    std::shared_ptr<CameraComponent> cameraComp;    // カメラコンポーネント（行列計算用）
    std::unique_ptr<StageManager> stageManager;     // ステージ（地形）管理クラス

    std::map<std::string, TransformData> objectTransforms; // JSONから読み込んだ各パーツのローカル座標データ
    TransformData allOffset;                        // 車両全体を動かすためのオフセット座標データ
};