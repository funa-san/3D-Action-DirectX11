#pragma once
#include <d3d11.h>
#include <memory>
#include <string>
#include <DirectXMath.h>
#include "Sprite2D.h"

// 循環参照を防ぐための前方宣言
enum class LobbyState;

/**
 * @class LobbyUIManager
 * @brief ロビー画面の2D UI（ロゴやプログレスバー）の描画・アニメーション・設定保存を専門に管理するクラス
 * @details
 * 単一責任の原則（SRP）に基づき、LobbySceneからUIの具体的な計算ロジックや
 * JSONファイルによる設定のセーブ/ロード処理を引き受けます。
 */
class LobbyUIManager
{
private:
    // 2D UIスプライト
    std::unique_ptr<Sprite2D> m_soloLogo;
    std::unique_ptr<Sprite2D> m_multiLogo;
    std::unique_ptr<Sprite2D> m_lobbyBar;

    // UIの現在位置（アニメーション用）
    DirectX::XMFLOAT2 m_soloCurrentPos;
    DirectX::XMFLOAT2 m_multiCurrentPos;
    DirectX::XMFLOAT2 m_lobbyBarCurrentPos;

    // ImGui操作＆JSON保存用の目標位置とスケール
    DirectX::XMFLOAT2 m_soloTargetPos = { 640.0f, 300.0f };
    DirectX::XMFLOAT2 m_soloScale = { 0.5f, 0.5f };

    DirectX::XMFLOAT2 m_multiTargetPos = { 640.0f, 450.0f };
    DirectX::XMFLOAT2 m_multiScale = { 0.5f, 0.5f };

    DirectX::XMFLOAT2 m_lobbyBarTargetPos = { 640.0f, 600.0f };
    DirectX::XMFLOAT2 m_lobbyBarScale = { 0.6f, 0.6f };

    float m_uiLerpSpeed = 0.05f; ///< アニメーションの補間速度

    // 選択状態のアニメーション用倍率（1.0が基準）
    float m_soloAnimScale = 1.0f;
    float m_multiAnimScale = 1.0f;

    const std::string m_lobbyConfigPath = "Asset/Config/lobby_config.json"; ///< 設定ファイルの保存先

    /**
     * @brief UIの座標やスケール設定をJSONファイルから読み込む
     */
    void LoadConfig();

    /**
     * @brief UIの座標やスケール設定をJSONファイルに保存する
     */
    void SaveConfig();

public:
    LobbyUIManager() = default;
    ~LobbyUIManager() = default;

    /**
     * @brief UIスプライトのロードと初期配置を行う
     * @param device DirectX11デバイス
     */
    void Init(ID3D11Device* device);

    /**
     * @brief 状態に応じたUIのアニメーション座標計算と、UV（ゲージ）の更新を行う
     * @param state 現在のロビーの状態
     * @param readyCount 現在準備完了しているプレイヤーの人数
     */
    void Update(LobbyState state, int readyCount, int cursorIndex = 0);

    /**
     * @brief 状態に応じて必要なUIスプライトを描画する
     * @param state 現在のロビーの状態
     */
    void Draw(LobbyState state);

    /**
      * @brief デバッグ用およびプレイヤー案内のImGuiを描画する
      * @param isModeSelected モードが選択済みか（マルチ待機中か）
      * @param isHost 自分がホスト（部屋長）かどうか
      * @param isMeReady 自分自身が準備完了しているか
      * @param currentPlayers 部屋にいる現在の人数
      * @param readyPlayers 準備完了している人数
      * @param maxPlayers マッチングに必要な最大人数
      */
    void DrawImGui(bool isModeSelected, bool isHost, bool isMeReady, int currentPlayers, int readyPlayers, int maxPlayers);

    /**
     * @brief ロゴが画面外へ退場するアニメーションが完了したかどうかを判定する
     * @return true 退場完了 / false アニメーション中
     */
    bool IsTransitionComplete() const;
};