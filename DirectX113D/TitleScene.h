#pragma once
#include "Scene.h"
#include "GameObject.h"
#include "CameraComponent.h"
#include "TransformData.h"
#include "StageManager.h"
#include "Sprite2D.h"
#include "EditorPanels.h"

#include <vector>
#include <memory>
#include <DirectXMath.h>
#include <map>
#include <string>

class TitleScene : public Scene
{
private:
    ID3D11Device* m_pDevice = nullptr;
    float m_waitTime = 0.5f;   // シーン開始直後の入力受付待機時間（秒）

    bool m_isEnterPressed = false;

    // 3D空間・モデル用
    std::vector<std::unique_ptr<GameObject>> m_gameObjects;
    GameObject* m_skyBoxObject = nullptr;
    GameObject* m_cameraObject = nullptr;
    std::shared_ptr<CameraComponent> m_cameraComp;
    std::unique_ptr<StageManager> m_stageManager;
    DirectX::XMMATRIX m_view;
    DirectX::XMMATRIX m_proj;


    // 車体と4つのタイヤのモデル
    GameObject* m_titleCar = nullptr;
    GameObject* m_wheelFL = nullptr;
    GameObject* m_wheelFR = nullptr;
    GameObject* m_wheelRL = nullptr;
    GameObject* m_wheelRR = nullptr;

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


    // UIの設定値（ImGui操作＆JSON保存用）
    DirectX::XMFLOAT2 m_logoPos = { 640.0f, 180.0f };
    DirectX::XMFLOAT2 m_logoScale = { 0.6f, 0.6f };

    DirectX::XMFLOAT2 m_buttonPos = { 640.0f, 580.0f };
    DirectX::XMFLOAT2 m_buttonScale = { 0.5f, 0.5f };

    // 演出用の変数
    bool m_isTransitioning = false;  // 演出中かどうか
    float m_transitionUiSpeed = 0.0f; // UIが左へ飛んでいくスピード（px/秒）

    const std::string m_titleConfigPath = "Asset/Config/title_config.json"; // 保存先


    EditorPanels m_editorPanels; ///< 右側の設定パネルと、ゲーム画面の下のコンソール（デバッグビルドのみ）

    // 設定の保存と読み込み関数
    void SaveConfig();
    void LoadConfig();

public:
    void Init(ID3D11Device* device) override;
    void Update() override;
    void Draw(ID3D11DeviceContext* context) override;
    void DrawUI(ID3D11DeviceContext* context) override;

    /// @brief 右側の設定パネルが使っている幅（リリースビルドでは描かないので 0）
    float GetEditorPanelWidth() const override { return m_editorPanels.GetPanelWidth(); }
};