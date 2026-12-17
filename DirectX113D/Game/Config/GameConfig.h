#pragma once
#include <string>
#include <map>
#include <memory>
#include <DirectXMath.h>
#include "Engine/Utility/TransformData.h"
#include "Engine/Graphics/Camera/Camera.h"

/**
 * @class GameConfig
 * @brief ゲームの初期設定や配置データの読み書きを専門に行うクラス
 * @details 外部ライブラリをこのクラス内に隠蔽し、SceneとファイルI/Oを分離します。
 */
class GameConfig
{
public:
    /**
     * @brief カメラ・車の部品の姿勢・車全体の大きさを保存する
     * @details 車全体の位置と向き（all_offset の pos と rot）は、ファイルにある値のまま残す。
     *          レース中の allOffset は今の姿勢なので、書くとタイトルの展示の車の向きが変わってしまう
     */
    static void SaveTransformConfig(
        const std::string& savePath,
        const Camera* camera,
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