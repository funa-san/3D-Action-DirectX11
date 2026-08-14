#pragma once
#include "Scene.h"
#include "GameObject.h"
#include "CameraComponent.h"
#include "TransformData.h"
#include "SkyBox.h"         
#include "StageManager.h"   
#include "Sprite2D.h"

#include <memory>
#include <DirectXMath.h>
#include <map>
#include <string>

class TitleScene : public Scene
{
private:
    ID3D11Device* m_pDevice = nullptr;
    int m_waitTime = 30;

    bool m_isEnterPressed = false;

    // 3D空間・モデル用
    std::unique_ptr<GameObject> m_cameraObject;
    std::shared_ptr<CameraComponent> m_cameraComp;
    DirectX::XMMATRIX m_view;
    DirectX::XMMATRIX m_proj;

    std::unique_ptr<SkyBox> m_pSkyBox;
    std::unique_ptr<StageManager> m_stageManager;

    // 車体と4つのタイヤのモデル
    std::unique_ptr<GameObject> m_titleCar;
    std::unique_ptr<GameObject> m_wheelFL;
    std::unique_ptr<GameObject> m_wheelFR;
    std::unique_ptr<GameObject> m_wheelRL;
    std::unique_ptr<GameObject> m_wheelRR;

    // 2D UI
    std::unique_ptr<Sprite2D> m_titleLogo;
    std::unique_ptr<Sprite2D> m_pressButton;
    float m_alphaTimer = 0.0f; // ボタン点滅用タイマー

    std::map<std::string, TransformData> m_objectTransforms;
    TransformData* m_pTransCar = nullptr;
    TransformData* m_pTransFL = nullptr;
    TransformData* m_pTransFR = nullptr;
    TransformData* m_pTransRL = nullptr;
    TransformData* m_pTransRR = nullptr;
    TransformData m_allOffset;

    float m_carRotation = 0.0f;

    // UIの設定値（ImGui操作＆JSON保存用）
    DirectX::XMFLOAT2 m_logoPos = { 640.0f, 180.0f };
    DirectX::XMFLOAT2 m_logoScale = { 0.6f, 0.6f };

    DirectX::XMFLOAT2 m_buttonPos = { 640.0f, 580.0f };
    DirectX::XMFLOAT2 m_buttonScale = { 0.5f, 0.5f };

    // 演出用の変数
    bool m_isTransitioning = false;  // 演出中かどうか
    float m_transitionUiSpeed = 0.0f; // UIが右へ飛んでいくスピード
    float m_transitionSpinSpeed = 0.3f; // 車が回転するスピード

    const std::string m_titleConfigPath = "Asset/Config/title_config.json"; // 保存先

    void ApplyTransform(GameObject* obj, const TransformData& local, float rotY);

    // 設定の保存と読み込み関数
    void SaveConfig();
    void LoadConfig();

public:
    void Init(ID3D11Device* device) override;
    void Update() override;
    void Draw(ID3D11DeviceContext* context) override;
};