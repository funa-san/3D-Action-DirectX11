/**
 * @file DebugUIManager.h
 * @brief 開発用・デバッグ用のImGui描画を専門に行う管理クラス
 * @details
 * UIの描画コードをGameSceneから完全に分離
 */
#pragma once
#include "Game/Debug/RaceDebugOverlay.h"
#include "Engine/Utility/TransformData.h"
#include "Tools/GameSceneUIEditor.h"
#include "Engine/Core/TimeManager.h"
#include "Engine/Debug/EditorPanels.h"
#include "Tools/NetworkMonitorPanel.h"
#include "Tools/ServerLogPanel.h"

#include <d3d11.h>
#include <string>
#include <map>
#include <memory>

class CarController;
class Camera;
class MultiplayerManager;
class RemoteCarManager;
class RemoteCarSounds;
class GameSceneUI;
class LocalBotManager;

/// @brief レース中の開発用画面の中身（ゲームの層からは IRaceDebugOverlay として見える）
class DebugUIManager : public IRaceDebugOverlay
{
private:
    ID3D11Device* m_pDevice = nullptr;
    CarController* m_carController = nullptr; ///< 自車を動かす部品（持ち主は自車の GameObject）
    Camera* m_camera = nullptr; ///< カメラ（持ち主はシーン）
    TransformData* m_pAllOffset = nullptr;
    std::map<std::string, TransformData>* m_pObjectTransforms = nullptr;
    std::string m_savePath;
    std::string m_collisionSaveResult; ///< 当たり判定の設定を保存した結果（押した後だけ出す）
    MultiplayerManager* m_multiplayerManager = nullptr;
    RemoteCarManager* m_remoteCars = nullptr; ///< 他車（持ち主はシーン）
    RemoteCarSounds* m_remoteCarSounds = nullptr; ///< 他車の音（持ち主はシーン）
    LocalBotManager* m_localBots = nullptr;   ///< ゲームの中の bot（持ち主は Application）
    TimeManager& m_time;                      ///< フレームレートの上限を変える時計（持ち主は Application）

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
    /**
     * @param targets 画面が見たり書き換えたりするもの（どれもこの画面より長く生きる）
     * @param time フレームレートの上限を変える時計（持ち主は Application。この画面より長く生きる）
     */
    DebugUIManager(const RaceDebugTargets& targets, TimeManager& time);

    /**
     * @brief ImGui の各種ウィンドウを描く（「ステージエディタを開く」が押されたら、エディタへ切り替える）
     */
    void Draw() override;

    /// @brief Inspector の今の幅（まだ一度も描いていなければ 0）
    float GetPanelWidth() const override { return m_editorPanels.GetPanelWidth(); }
};