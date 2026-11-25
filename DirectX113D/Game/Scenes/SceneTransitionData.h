#pragma once
#include <memory>
#include <map>
#include <string>
#include <DirectXMath.h>

#include "Engine/Object/GameObject.h"
#include "Engine/Graphics/Camera/CameraComponent.h"
#include "Engine/Graphics/Model/SkyBox.h"
#include "Game/Stage/StageManager.h"
#include "Engine/Utility/TransformData.h"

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
    GameObject* titleCar = nullptr;         // 展示の車（車体とタイヤをまとめた1台）

    CameraComponent* cameraComp = nullptr;          // カメラコンポーネント（持ち主は cameraObject）
    std::unique_ptr<StageManager> stageManager;     // ステージ（地形）管理クラス

    std::map<std::string, TransformData> objectTransforms; // JSONから読み込んだ各パーツのローカル座標データ
    TransformData allOffset;                        // 車両全体を動かすためのオフセット座標データ
};