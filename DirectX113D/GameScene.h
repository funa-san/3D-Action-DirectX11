#pragma once

#include "Scene.h"
#include "Model.h"
#include "GameObject.h"
#include "StageObject.h"
#include "StageManager.h"
#include "CameraComponent.h"
#include "SkyBox.h"
#include "MultiplayerManager.h"
#include "TransformData.h"
#include "DebugUIManager.h"
#include "RaceManager.h"
#include "Texture2D.h"
#include "Sprite2D.h"

#include <vector>
#include <map>
#include <PxPhysicsAPI.h>

// 前方宣言
class CarController;

class GameScene : public Scene
{
private:
    std::shared_ptr<CarController> m_carController;

    // カメラ
    std::unique_ptr<GameObject> m_cameraObject;
    std::shared_ptr<CameraComponent> m_cameraComp;
    DirectX::XMFLOAT3 m_cameraEye = { 0.0f, 10.0f, -500.0f };
    DirectX::XMFLOAT3 m_cameraTarget = { 0.0f, 0.0f, 0.0f };

    // JSONから読み込んだ距離と高さを一時保存する変数
    float m_cameraDistance = 400.0f;
    float m_cameraHeight = 120.0f;

    // スカイドーム用変数
    std::unique_ptr<SkyBox> m_pSkyBox;

    // 設定・保存関連
    const std::string m_savePath = "Asset/Config/transform.json";

    std::map<std::string, TransformData> m_objectTransforms;
    TransformData m_allOffset;

    // オブジェクト管理
    std::vector<std::unique_ptr<GameObject>> m_gameObjects;

    StageManager m_stageManager;

    // 行列
    DirectX::XMMATRIX m_world;
    DirectX::XMMATRIX m_view;
    DirectX::XMMATRIX m_proj;

    // デバイス保持（エディタでの生成用）
    ID3D11Device* m_pDevice = nullptr;

    physx::PxRigidDynamic* m_carActor = nullptr;

    DebugUIManager m_debugUIManager;

    RaceManager m_raceManager;

    // UI用のテクスチャ
    std::unique_ptr<Texture2D> m_uiSpeedometer;
    std::unique_ptr<Texture2D> m_uiRank;
    std::unique_ptr<Sprite2D> m_speedDigits[3]; // スピードメーターの3桁

public:
    virtual ~GameScene();
    void Init(ID3D11Device* device) override;
    void Update() override;
    void Draw(ID3D11DeviceContext* context) override;
};