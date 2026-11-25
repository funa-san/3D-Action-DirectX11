#pragma once
#include "Engine/Scene/Scene.h"
#include "Game/Stage/StageManager.h"
#include "Tools/EditorCamera.h"
#include "Engine/Graphics/Model/SkyBox.h"
#include "Game/Stage/Spline.h"
#include "Game/Stage/RoadMeshGenerator.h"
#include "Engine/Graphics/Model/Model.h"
#include "Tools/StageEditorUI.h"

#include <memory>

class ModelType; // 前方宣言

class StageEditorScene : public Scene
{
private:
    std::unique_ptr<EditorCamera> m_camera;
    StageManager m_stageManager;
    // エディタUIの描画を担当する
    StageEditorUI m_stageEditorUI;
    ID3D11Device* m_pDevice = nullptr;

    std::unique_ptr<SkyBox> m_pSkyBox;

    Spline m_editingSpline;
    RoadMeshGenerator m_roadGenerator;
    std::unique_ptr<Model> m_dynamicRoadModel; // 生成した道を描画するためのモデル
    std::unique_ptr<Model> m_dynamicKerbModel;

    ModelType* m_pMarkerModel = nullptr;

    void UpdateCamera();

public:
    StageEditorScene() = default;
    virtual ~StageEditorScene() override;

    virtual void Init(ID3D11Device* device) override;
    virtual void Update() override;
    virtual void Draw(ID3D11DeviceContext* context) override;
};