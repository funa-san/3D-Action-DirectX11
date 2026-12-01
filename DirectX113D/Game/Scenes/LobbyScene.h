#pragma once
#include "Engine/Scene/Scene.h"
#include "Game/Scenes/SceneTransitionData.h"
#include "Engine/Object/GameObject.h"
#include "Engine/Graphics/Camera/CameraComponent.h"
#include "Game/Stage/StageManager.h"
#include "Engine/Utility/TransformData.h"
#include "Engine/Graphics/Sprite/Sprite2D.h"
#include "Game/UI/LobbyUIManager.h"
#include "Game/Debug/LobbyDebugOverlay.h"
#include "Engine/Input/MenuCursorInput.h"

#include <memory>
#include <map>
#include <string>
#include <DirectXMath.h>

enum class LobbyState
{
    ModeSelect,         // モード選択画面（ソロ/マルチロゴ表示中）
    TransitionToMulti,  // マルチ選択直後（ロゴ退場アニメーション中）
    RoomSelect,         // 部屋の一覧から入る部屋を選んでいる
    WaitingForMatch     // 部屋の中でマッチング待機中（プレイヤーの帯を表示中）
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
    float m_waitTime = 0.5f;            // シーン遷移直後のキー誤爆を防ぐための待機時間（秒）

    // カーソルの状態（0 = ソロモード、1 = マルチモード）
    int m_cursorIndex = 0;
    int m_roomCursor = 0;      // 部屋の一覧で選んでいる行（0 = おまかせ、1〜 = 部屋）
    MenuCursorInput m_cursorInput; ///< 上下の選択（スティックは倒しっぱなしで1回だけ）

    // 現在のUIの状態を管理する変数
    LobbyState m_state = LobbyState::ModeSelect;

    std::unique_ptr<LobbyUIManager> m_uiManager; // UIの描画と設定を管理するマネージャー
    std::unique_ptr<IDevOverlay> m_devOverlay;   ///< 開発用の画面（UI より後に作り先に消す。開発ツールを入れないビルドでは空）

    // 3D空間・モデル用
    std::vector<std::unique_ptr<GameObject>> m_gameObjects;

    // TitleSceneから引き継いだ3Dデータ群
    GameObject* m_cameraObject = nullptr;
    CameraComponent* m_cameraComp = nullptr; ///< カメラ（持ち主はカメラの GameObject）
    GameObject* m_skyBoxObject = nullptr;
    std::unique_ptr<StageManager> m_stageManager;

    GameObject* m_titleCar = nullptr; ///< 展示の車（車体とタイヤをまとめた1台）

    DirectX::XMMATRIX m_view;           // ビュー行列
    DirectX::XMMATRIX m_proj;           // プロジェクション行列
    std::map<std::string, TransformData> m_objectTransforms;
    TransformData m_allOffset;

    // 通知（切断・入室拒否）の表示
    static constexpr float NOTICE_DISPLAY_SEC = 3.0f;
    const char* m_noticeText = nullptr;
    float m_noticeTimer = 0.0f;

    /**
     * @brief 入室拒否・切断時に、通知を出してモード選択へ戻す
     */
    void ReturnToModeSelect();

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
     * @brief 部屋の一覧で選ぶ・入る・モード選択へ戻る
     */
    void ProcessRoomSelectLogic();

    /// @brief 戻るの入力（Esc / B ボタン）
    bool IsBackPressed() const;

    // 背景や車をセットアップする関数
    void SetupShowroom(ID3D11Device* device);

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
    void DrawUI(ID3D11DeviceContext* context) override;

    /// @brief 右側の設定パネルが使っている幅（リリースビルドでは描かないので 0）
    float GetEditorPanelWidth() const override { return m_devOverlay ? m_devOverlay->GetPanelWidth() : 0.0f; }
};