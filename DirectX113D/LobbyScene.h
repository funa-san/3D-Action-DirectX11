#pragma once
#include "Scene.h"
#include "SceneTransitionData.h"
#include "GameObject.h"
#include "CameraComponent.h"
#include "SkyBox.h"
#include "StageManager.h"
#include "TransformData.h"
#include "Sprite2D.h"
#include "LobbyUIManager.h"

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

    // カーソルの状態（0 = ソロモード、1 = マルチモード）
    int m_cursorIndex = 0;
    bool m_stickMoved = false; // スティックの連続入力を防ぐフラグ

    // 現在のUIの状態を管理する変数
    LobbyState m_state = LobbyState::ModeSelect;

    std::unique_ptr<LobbyUIManager> m_uiManager; // UIの描画と設定を管理するマネージャー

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
    TransformData* m_pTransCar = nullptr;
    TransformData* m_pTransFL = nullptr;
    TransformData* m_pTransFR = nullptr;
    TransformData* m_pTransRL = nullptr;
    TransformData* m_pTransRR = nullptr;
    TransformData m_allOffset;
    float m_carRotation = 0.0f;         // 現在の車の回転角度

    /**
     * @brief 3Dモデル（背景、車体、タイヤ）の更新処理を行う
     * @details ステージの更新、車の回転計算、および行列の適用をこのメソッドに集約します。
     */
    void Update3DModels();

    /**
     * @brief 現在のシーン状態に応じた入出力およびネットワークロジックの振り分けを行う
     */
    void ProcessStateLogic();

    /**
     * @brief モード選択中（ソロ/マルチ）のキー入力と画面遷移のロジックを処理する
     */
    void ProcessModeSelectLogic();

    /**
     * @brief マルチプレイ待機中のネットワーク受信およびゲーム開始ロジックを処理する
     */
    void ProcessWaitingLogic();

    /**
     * @brief JSONのローカル座標と全体の回転を加味してオブジェクトの姿勢を更新する
     * @param obj 姿勢を適用する対象のGameObjectポインタ
     * @param local 対象オブジェクトのローカルTransformデータ
     * @param rotY 全体に適用するY軸の回転角度（度数法）
     */
    void ApplyTransform(GameObject* obj, const TransformData& local, float rotY);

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