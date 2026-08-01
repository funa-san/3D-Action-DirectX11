#pragma once

#include "TransformData.h"

#include <d3d11.h>
#include <string>
#include <map>
#include <memory>

// 前方宣言
class CarController;
class CameraComponent;
class MultiplayerManager;

/**
 * @class DebugUIManager
 * @brief 開発用・デバッグ用のImGui描画を専門に行うクラス
 * @details
 * GameSceneからUI関連の処理を分離し、シーンクラスの肥大化を防ぎます。
 */
class DebugUIManager
{
private:
    ID3D11Device* m_pDevice = nullptr;
    std::shared_ptr<CarController> m_carController;
    std::shared_ptr<CameraComponent> m_cameraComp;
    TransformData* m_pAllOffset = nullptr;
    std::map<std::string, TransformData>* m_pObjectTransforms = nullptr;
    std::string m_savePath;
    MultiplayerManager* m_multiplayerManager = nullptr;

public:
    DebugUIManager() = default;
    ~DebugUIManager() = default;

    /**
     * @brief デバッグUIに必要な各種変数の参照を登録する
     */
    void Init(
        ID3D11Device* device,
        std::shared_ptr<CarController> carController,
        std::shared_ptr<CameraComponent> cameraComp,
        TransformData* allOffset,
        std::map<std::string, TransformData>* objectTransforms,
        const std::string& savePath,
        MultiplayerManager* multiplayerManager
    );

    /**
     * @brief ImGuiの描画を行う
     * @return シーン遷移（StageEditorへの移動）が要求された場合はtrueを返す
     */
    bool Draw();
};