#pragma once
#include "Scene.h"
#include "StageManager.h"
#include "Camera.h"
#include "SkyBox.h"

#include <memory>

class StageEditorScene : public Scene
{
private:
    std::unique_ptr<Camera> m_camera;
    StageManager m_stageManager;
    ID3D11Device* m_pDevice = nullptr;

    std::unique_ptr<SkyBox> m_pSkyBox;

    void UpdateCamera();

public:
    StageEditorScene() = default;
    virtual ~StageEditorScene() override;

    virtual void Init(ID3D11Device* device) override;
    virtual void Update() override;
    virtual void Draw(ID3D11DeviceContext* context) override;
};