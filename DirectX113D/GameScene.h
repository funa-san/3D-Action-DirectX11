#pragma once
#include "Scene.h"
#include "Model.h"
#include "GameObject.h"
#include "StageObject.h"
#include "StageManager.h"
#include "Camera.h"
#include "SkyBox.h"
#include "DebugDraw.h"

#include <nlohmann/json.hpp>
#include <vector>
#include <map>
#include <PxPhysicsAPI.h>


using json = nlohmann::json;

class GameScene : public Scene
{
private:
	struct TransformData {
		float posX = 0.0f, posY = 0.0f, posZ = 0.0f;
		float rotX = 0.0f, rotY = 0.0f, rotZ = 0.0f;
		float scale = 1.0f;
	} m_transform;

    // --- 車の挙動パラメータ ---
    float m_carSpeed = 0.0f;          // 現在のスピード
    float m_carAcceleration = 0.3f;   // 加速度（アクセルを踏んだ時のパワー）
    float m_carFriction = 0.98f;      // 摩擦（何もしない時に自然に減速する割合）
    float m_carMaxSpeed = 25.0f;      // 最高速度


    // カメラ
    std::unique_ptr<Camera> m_camera;
    DirectX::XMFLOAT3 m_cameraEye = { 0.0f, 10.0f, -500.0f };
    DirectX::XMFLOAT3 m_cameraTarget = { 0.0f, 0.0f, 0.0f };

    std::unique_ptr<DebugDraw> m_debugDraw;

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

    // 影（シャドウマッピング）用リソース
    ID3D11Texture2D* m_pShadowMap = nullptr; // テクスチャ本体
    ID3D11DepthStencilView* m_pShadowDSV = nullptr; // パス1：書き込み用（深さ）
    ID3D11ShaderResourceView* m_pShadowSRV = nullptr; // パス2：読み込み用（テクスチャとして）

    // 影の綺麗さ（解像度）。高すぎると重くなるのでまずは2048か4096あたりで。
    const int SHADOW_MAP_SIZE = 4096;

public:
    virtual ~GameScene();
    void Init(ID3D11Device* device) override;
    void Update() override;
    void Draw(ID3D11DeviceContext* context) override;

    void SaveToJson();
    void LoadFromJson();
    void ApplyTransform(const std::string& name, GameObject* obj);
};

