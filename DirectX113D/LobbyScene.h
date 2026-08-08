#pragma once
#include "Scene.h"
#include "SceneTransitionData.h"
#include "GameObject.h"
#include "CameraComponent.h"
#include "SkyBox.h"
#include "StageManager.h"
#include "TransformData.h"
#include "Sprite2D.h"
#include <memory>
#include <map>
#include <string>
#include <DirectXMath.h>

enum class LobbyState
{
    ModeSelect,         // モード選択画面（ソロ/マルチロゴ表示中）
    TransitionToMulti,  // マルチ選択直後（ロゴ退場 ＆ バー入場アニメーション中）
    WaitingForMatch     // マッチング待機中（プログレスバー表示中）
};

/**
 * @class LobbyScene
 * @brief プレイヤーのモード選択およびオンラインマッチング待機を行うシーン
 * @details
 * TitleSceneから3D背景や車のデータを引き継ぎ、シームレスにUIのみを切り替えて表示します。
 * ImGuiを使用してモード選択やマッチングのプログレスを表示します。
 */
class LobbyScene : public Scene
{
private:
    bool m_isReady = false;             // プレイヤー自身の準備が完了したかどうか
    ID3D11Device* m_pDevice = nullptr;  // 描画用DirectX11デバイスのポインタ
    int m_waitTime = 30;                // シーン遷移直後のキー誤爆を防ぐための待機フレーム数

    // 現在のUIの状態を管理する変数
    LobbyState m_state = LobbyState::ModeSelect;

    // TitleSceneから引き継いだ3Dデータ群
    std::unique_ptr<GameObject> m_cameraObject;
    std::shared_ptr<CameraComponent> m_cameraComp;
    std::unique_ptr<SkyBox> m_pSkyBox;
    std::unique_ptr<StageManager> m_stageManager;

    std::unique_ptr<GameObject> m_titleCar;
    std::unique_ptr<GameObject> m_wheelFL;
    std::unique_ptr<GameObject> m_wheelFR;
    std::unique_ptr<GameObject> m_wheelRL;
    std::unique_ptr<GameObject> m_wheelRR;

    DirectX::XMMATRIX m_view;           // ビュー行列
    DirectX::XMMATRIX m_proj;           // プロジェクション行列
    std::map<std::string, TransformData> m_objectTransforms;
    TransformData m_allOffset;
    float m_carRotation = 0.0f;         // 現在の車の回転角度

    // 2D UIとアニメーション・設定値
    std::unique_ptr<Sprite2D> m_soloLogo;
    std::unique_ptr<Sprite2D> m_multiLogo;

    // UIの現在の位置
    DirectX::XMFLOAT2 m_soloCurrentPos;
    DirectX::XMFLOAT2 m_multiCurrentPos;

    // ImGui操作＆JSON保存用の目標位置とスケール
    DirectX::XMFLOAT2 m_soloTargetPos = { 640.0f, 300.0f };
    DirectX::XMFLOAT2 m_soloScale = { 0.5f, 0.5f };

    DirectX::XMFLOAT2 m_multiTargetPos = { 640.0f, 450.0f };
    DirectX::XMFLOAT2 m_multiScale = { 0.5f, 0.5f };

    // マッチング待機プログレスバー関連
    std::unique_ptr<Sprite2D> m_lobbyBar; // 待機人数UI
    DirectX::XMFLOAT2 m_lobbyBarTargetPos = { 640.0f, 600.0f }; // 目標位置
    DirectX::XMFLOAT2 m_lobbyBarScale = { 0.6f, 0.6f };     // スケール
    DirectX::XMFLOAT2 m_lobbyBarCurrentPos; // 現在位置（アニメーション用）

    // アニメーションの補間速度（0.0～1.0。1.0に近いほど一瞬で移動する）
    float m_uiLerpSpeed = 0.05f;

    const std::string m_lobbyConfigPath = "Asset/Config/lobby_config.json"; // 保存先

    // UV切り替え関数
    void UpdateLobbyBarUV();

    /**
     * @brief JSONのローカル座標と全体の回転を加味してオブジェクトの姿勢を更新する
     * @param obj 姿勢を適用する対象のGameObjectポインタ
     * @param local 対象オブジェクトのローカルTransformデータ
     * @param rotY 全体に適用するY軸の回転角度（ラジアンではなく度数法）
     */
    void ApplyTransform(GameObject* obj, const TransformData& local, float rotY);

    // 設定の保存と読み込み関数
    void SaveConfig();
    void LoadConfig();

public:
    /**
     * @brief デフォルトコンストラクタ
     */
    LobbyScene() = default;

    /**
     * @brief シームレス遷移用コンストラクタ
     * @param data TitleSceneから引き継ぐ全データが格納されたDTO
     * @details dataはムーブセマンティクスで受け取り、メモリの再確保を回避します。
     */
    LobbyScene(TitleToLobbyData&& data);

    /**
     * @brief シーンの初期化を行う
     * @param device DirectX11デバイス
     */
    void Init(ID3D11Device* device) override;

    /**
     * @brief 毎フレームの更新処理（入力判定やロビー状態の更新など）
     */
    void Update() override;

    /**
     * @brief 描画処理（3Dモデルの描画とImGuiによるUI描画）
     * @param context DirectX11デバイスコンテキスト
     */
    void Draw(ID3D11DeviceContext* context) override;
};