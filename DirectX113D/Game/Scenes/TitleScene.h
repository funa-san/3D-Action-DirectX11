#pragma once
#include "Engine/Scene/Scene.h"
#include "Engine/Object/GameObject.h"
#include "Engine/Graphics/Camera/Camera.h"
#include "Engine/Graphics/Model/SkyBox.h"
#include "Engine/Utility/TransformData.h"
#include "Game/Stage/StageManager.h"
#include "Engine/Graphics/Sprite/Sprite2D.h"
#include "Game/Debug/TitleDebugOverlay.h"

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
    std::unique_ptr<SkyBox> m_skyBox; ///< 空（持ち主はこのシーン。ロビーへそのまま引き継ぐ）
    std::unique_ptr<Camera> m_camera; ///< 固定のカメラ（持ち主はこのシーン。ロビーへそのまま引き継ぐ）
    std::unique_ptr<StageManager> m_stageManager;
    DirectX::XMMATRIX m_view;
    DirectX::XMMATRIX m_proj;

    // 2D UI
    std::unique_ptr<Sprite2D> m_titleLogo;
    std::unique_ptr<Sprite2D> m_pressButton;
    float m_alphaTimer = 0.0f; // ボタン点滅用タイマー

    std::map<std::string, TransformData> m_objectTransforms;
    // 展示の車（車体とタイヤをまとめた1台）
    GameObject* m_titleCar = nullptr;
    TransformData m_allOffset;


    // UIの設定値（ImGui操作＆JSON保存用）
    DirectX::XMFLOAT2 m_logoPos = { 640.0f, 180.0f };
    DirectX::XMFLOAT2 m_logoScale = { 0.6f, 0.6f };

    DirectX::XMFLOAT2 m_buttonPos = { 640.0f, 580.0f };
    DirectX::XMFLOAT2 m_buttonScale = { 0.5f, 0.5f };

    // 演出用の変数
    bool m_isTransitioning = false;  // 演出中かどうか
    float m_transitionUiSpeed = 0.0f; // UIが左へ飛んでいくスピード（px/秒）
    float m_transitionSlideX = 0.0f;  ///< UIを置き場所から左へずらしている量（px）。置き場所の値は変えない
    float m_transitionTime = 0.0f;    ///< 決定してからの時間（秒）

    // 車の演出（登場でドリフトしながら滑り込む → 回転台で回る → 決定で空転して速く回る）
    float m_carIntroTime = 0.0f;      ///< 登場の演出の時間（秒）。決定が登場の途中なら速く進める
    bool m_carIntroDone = false;      ///< 登場が終わって、回転台が回り始めたか
    bool m_carDonutStarted = false;   ///< 決定の後、回転台を速く回し始めたか

    const std::string m_titleConfigPath = "Asset/Config/title_config.json"; // 保存先


    std::unique_ptr<IDevOverlay> m_devOverlay; ///< 開発用の画面（右側の設定パネルと、下のコンソール。開発ツールを入れないビルドでは空）

    // 設定の保存と読み込み関数
    void SaveConfig();
    void LoadConfig();

    /// @brief 展示の車の動き（登場・待機・決定）を計算して、回転台に重ねる
    void UpdateCarShow(float dt);

public:
    void Init(ID3D11Device* device) override;
    void Update(float dt) override;
    void Draw(ID3D11DeviceContext* context) override;
    void DrawUI(ID3D11DeviceContext* context) override;

    /// @brief 右側の設定パネルが使っている幅（開発用の画面が無ければ 0）
    float GetEditorPanelWidth() const override { return m_devOverlay ? m_devOverlay->GetPanelWidth() : 0.0f; }
};