/**
 * @file DebugUIManager.h
 * @brief 開発用・デバッグ用のImGui描画を専門に行う管理クラス
 * @details
 * UIの描画コードをGameSceneから完全に分離
 */
#pragma once
#include "Engine/Utility/TransformData.h"
#include "Tools/GameSceneUIEditor.h"
#include "Engine/Core/TimeManager.h"
#include "Tools/EditorPanels.h"
#include "Tools/NetworkMonitorPanel.h"
#include "Tools/ServerLogPanel.h"

#include <d3d11.h>
#include <string>
#include <map>
#include <memory>

class CarController;
class CameraComponent;
class MultiplayerManager;
class RemoteCarManager;
class GameSceneUI;

class DebugUIManager
{
private:
    ID3D11Device* m_pDevice = nullptr;
    CarController* m_carController = nullptr; ///< 自車を動かす部品（持ち主は自車の GameObject）
    CameraComponent* m_cameraComp = nullptr; ///< カメラ（持ち主はカメラの GameObject）
    TransformData* m_pAllOffset = nullptr;
    std::map<std::string, TransformData>* m_pObjectTransforms = nullptr;
    std::string m_savePath;
    MultiplayerManager* m_multiplayerManager = nullptr;
    RemoteCarManager* m_remoteCars = nullptr; ///< 他車（持ち主はシーン）

    // UI配置の調整パネル（ウィンドウはこのクラスが持ち、中身は専用クラスが描く）
    GameSceneUI* m_gameUI = nullptr;
    GameSceneUIEditor m_gameUIEditor;

    EditorPanels m_editorPanels;          ///< 右側のパネルと、ゲーム画面の下のパネル
    NetworkMonitorPanel m_networkMonitor; ///< ゲーム画面の下の通信モニター
    ServerLogPanel m_serverLogPanel;      ///< ゲーム画面の下の、サーバーのコンソールのログ

    /**
     * @brief ゲーム画面の下のパネルの中身（通信モニター・ログ・サーバーのログをタブで切り替える）
     */
    void DrawBottomPanelContents();

    /**
     * @brief 通信の状態とシミュレータを表示する
     */
    void DrawNetworkTab();

    /**
     * @brief 自車のTransform・カメラ・物理パラメータを表示する
     */
    void DrawPlayerTab();

    /**
     * @brief カメラの動き方（通常・加速・曲がる・ダッシュ）の調整と、camera.json の保存・読み込み
     */
    void DrawCameraTuning();

    /**
     * @brief ライティングとポストプロセスを表示する
     */
    void DrawGraphicsTab();

    /**
     * @brief ゲーム中UIの配置調整を表示する
     */
    void DrawGameUITab();

public:
    DebugUIManager() = default;
    ~DebugUIManager() = default;

    /**
     * @brief デバッグUIに必要な各種変数の参照を登録する
     */
    void Init(
        ID3D11Device* device,
        CarController* carController,
        CameraComponent* cameraComp,
        TransformData* allOffset,
        std::map<std::string, TransformData>* objectTransforms,
        const std::string& savePath,
        MultiplayerManager* multiplayerManager,
        RemoteCarManager* remoteCars,
        GameSceneUI* gameUI
    );

    /**
     * @brief 登録された情報に基づきImGuiの各種ウィンドウを描画する
     * @return bool シーン遷移（StageEditorへの移動など）が要求された場合はtrueを返す
     */
    bool Draw();

    /// @brief Inspector の今の幅（まだ一度も描いていなければ 0）
    float GetPanelWidth() const { return m_editorPanels.GetPanelWidth(); }
};