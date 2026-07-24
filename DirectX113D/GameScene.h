#pragma once
#include "Scene.h"
#include "Model.h"
#include "GameObject.h"
#include "StageObject.h"
#include "StageManager.h"
#include "Camera.h"
#include "SkyBox.h"
#include "NetworkManager.h"
#include "NetworkCar.h"
#include "TransformData.h"

#include <nlohmann/json.hpp>
#include <vector>
#include <map>
#include <PxPhysicsAPI.h>

using json = nlohmann::json;

// 前方宣言
class CarController;

class GameScene : public Scene
{
private:
    std::shared_ptr<CarController> m_carController;

    // カメラ
    std::unique_ptr<Camera> m_camera;
    DirectX::XMFLOAT3 m_cameraEye = { 0.0f, 10.0f, -500.0f };
    DirectX::XMFLOAT3 m_cameraTarget = { 0.0f, 0.0f, 0.0f };

    // スカイドーム用変数
    std::unique_ptr<SkyBox> m_pSkyBox;

    // 設定・保存関連
    const std::string m_savePath = "Asset/Config/transform.json";

    std::map<std::string, TransformData> m_objectTransforms;
    TransformData m_allOffset;

    // オブジェクト管理
    std::vector<std::unique_ptr<GameObject>> m_gameObjects;

    StageManager m_stageManager;

    NetworkManager m_networkManager;
    // クライアントIDをキーにして、他車を管理するリスト
    std::map<uint8_t, std::unique_ptr<NetworkCar>> m_networkCars;

    // 行列
    DirectX::XMMATRIX m_world;
    DirectX::XMMATRIX m_view;
    DirectX::XMMATRIX m_proj;

    // デバイス保持（エディタでの生成用）
    ID3D11Device* m_pDevice = nullptr;

    physx::PxRigidDynamic* m_carActor = nullptr;

    // ネットワーク接続用情報
    //uint16_t m_myPort = 0;       // 自分が待ち受けるポート
    //uint16_t m_targetPort = 0;   // 相手に送るポート
    uint8_t  m_myClientId = 0;   // 自分のプレイヤーID

    const uint16_t SERVER_PORT = 50000;
    const std::string SERVER_IP = "127.0.0.1";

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
    // デバッグUIの描画を専用の関数
    bool DrawDebugGUI();
    void ApplyTransform(const std::string& name, GameObject* obj);
};

