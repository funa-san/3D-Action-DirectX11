#pragma once
#include <string>
#include <map>
#include <memory>
#include <DirectXMath.h>
#include "Engine/Utility/TransformData.h"
#include "Engine/Graphics/Camera/CameraComponent.h"

/**
 * @class GameConfig
 * @brief ゲームの初期設定や配置データの読み書きを専門に行うクラス
 * @details 外部ライブラリをこのクラス内に隠蔽し、SceneとファイルI/Oを分離します。
 */
class GameConfig
{
public:
    static void SaveTransformConfig(
        const std::string& savePath,
        const CameraComponent* camera,
        const TransformData& allOffset,
        const std::map<std::string, TransformData>& objectTransforms);

    static bool LoadTransformConfig(
        const std::string& savePath,
        DirectX::XMFLOAT3& outCamEye,
        DirectX::XMFLOAT3& outCamTarget,
        float& outCamDist,
        float& outCamHeight,
        TransformData& outAllOffset,
        std::map<std::string, TransformData>& outObjTransforms);

    // タイトル/ロビーのカメラ座標だけを読み込む専用関数
    static bool LoadTitleConfig(
        const std::string& savePath,
        DirectX::XMFLOAT3& outCamEye,
        DirectX::XMFLOAT3& outCamTarget);
};