#pragma once
#include "Engine/Graphics/Sprite/Sprite2D.h"
#include "Engine/Debug/EditorPanels.h"
#include "Game/UI/UI2Text.h"
#include "Network/Session/ILobbyNetwork.h"

#include <d3d11.h>
#include <memory>
#include <string>
#include <array>
#include <optional>
#include <cstdint>
#include <DirectXMath.h>

// 循環参照を防ぐための前方宣言
enum class LobbyState;
class ISoundPlayer;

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
    const ILobbyNetwork* m_network = nullptr; ///< 部屋の人・準備・往復の時間を読む窓口（Init で受け取る）
    ISoundPlayer* m_sound = nullptr;          ///< プレイヤーの帯が出る時の音を鳴らす窓口（Init で受け取る）

    // 2D UIスプライト
    std::unique_ptr<Sprite2D> m_soloLogo;
    std::unique_ptr<Sprite2D> m_multiLogo;
    // プレイヤーごとのバーとテキスト画像
    std::unique_ptr<Sprite2D> m_lobbyBarBg;
    std::unique_ptr<Sprite2D> m_readyText;
    std::unique_ptr<Sprite2D> m_waitText;

    // UIの現在位置（アニメーション用）
    DirectX::XMFLOAT2 m_soloCurrentPos;
    DirectX::XMFLOAT2 m_multiCurrentPos;

    // 1P〜4Pのバーのアニメーション用現在座標
    std::array<DirectX::XMFLOAT2, 4> m_playerBarCurrentPos;

    DirectX::XMFLOAT2 m_soloTargetPos = { 640.0f, 300.0f };
    DirectX::XMFLOAT2 m_soloScale = { 0.5f, 0.5f };

    DirectX::XMFLOAT2 m_multiTargetPos = { 640.0f, 450.0f };
    DirectX::XMFLOAT2 m_multiScale = { 0.5f, 0.5f };

    // 1P〜4PのバーのImGui調整用目標座標
    std::array<DirectX::XMFLOAT2, 4> m_playerBarTargetPos = { {
        {640.0f, 150.0f},
        {640.0f, 300.0f},
        {640.0f, 450.0f},
        {640.0f, 600.0f}
    } };
    DirectX::XMFLOAT2 m_playerBarScale = { 0.8f, 0.8f };

    // 準備中のオフセットとスケール (1P〜4P)
    std::array<DirectX::XMFLOAT2, 4> m_waitTextOffset = { {
        {250.0f, 0.0f}, {250.0f, 0.0f}, {250.0f, 0.0f}, {250.0f, 0.0f}
    } };
    std::array<float, 4> m_waitTextScale = { 0.8f, 0.8f, 0.8f, 0.8f };

    // 準備完了のオフセットとスケール (1P〜4P)
    std::array<DirectX::XMFLOAT2, 4> m_readyTextOffset = { {
        {250.0f, 0.0f}, {250.0f, 0.0f}, {250.0f, 0.0f}, {250.0f, 0.0f}
    } };
    std::array<float, 4> m_readyTextScale = { 0.8f, 0.8f, 0.8f, 0.8f };

    // ゲームスタート案内UI
    std::unique_ptr<Sprite2D> m_startPromptUI; // LTRT.png
    DirectX::XMFLOAT2 m_startPromptPos = { 640.0f, 600.0f };
    DirectX::XMFLOAT2 m_startPromptScale = { 1.0f, 1.0f };

    // 部屋の名前・名前・往復の時間・操作の案内（UI2。ことばと数字は画像から切り出して並べる）
    UI2Text m_text;
    std::unique_ptr<Sprite2D> m_plateSprite; ///< 白い斜めの板（色を掛けて、部屋の一覧の行に敷く）
    std::unique_ptr<Sprite2D> m_segSprite;   ///< 選んでいる行の左の赤い線（板の斜めの辺に沿う）
    DirectX::XMFLOAT2 m_roomListPos = { 400.0f, 150.0f }; ///< 部屋の一覧の左上（見出しの位置）
    float m_roomRowSpacing = 62.0f;                        ///< 部屋の一覧の行の間隔
    DirectX::XMFLOAT2 m_hintPos = { 40.0f, 455.0f };   ///< 操作の案内の左上
    float m_hintScale = 0.5f;                          ///< 操作の案内の大きさ
    float m_nameOffsetX = 96.0f;                       ///< 名前の位置（帯の左端から）
    float m_pingOffsetX = 300.0f;                      ///< 往復の時間の位置（帯の左端から）
    float m_rowTextScale = 0.5f;                       ///< 帯の中の文字の大きさ（bot の回線の説明はこの 0.7 倍）

    float m_uiLerpSpeed = 0.05f; ///< アニメーションの補間速度

    // 選択状態のアニメーション用倍率（1.0が基準）
    float m_soloAnimScale = 1.0f;
    float m_multiAnimScale = 1.0f;

    //前フレームの部屋の人数を記録しておく変数
    size_t m_previousPlayerCount = 0;

    const std::string m_lobbyConfigPath = "Asset/Config/lobby_config.json"; ///< 設定ファイルの保存先


    EditorPanels m_editorPanels; ///< 右側の設定パネルと、ゲーム画面の下のコンソール（デバッグビルドのみ）

    /**
     * @brief UIの座標やスケール設定をJSONファイルから読み込む
     */
    void LoadConfig();

    /**
     * @brief UIの座標やスケール設定をJSONファイルに保存する
     */
    void SaveConfig();

    /**
     * @brief 帯の中の名前と、往復の時間・bot の回線を描く
     * @param id その人のID
     * @param x 帯の左端
     * @param y 帯の縦の中心
     */
    void DrawRowText(uint8_t id, float x, float y);

public:
    LobbyUIManager() = default;
    ~LobbyUIManager() = default;

    /**
     * @brief UIスプライトのロードと初期配置を行う
     * @param device DirectX11デバイス
     * @param network 部屋の人・準備・往復の時間を読む、ロビーの通信の窓口
     * @param sound プレイヤーの帯が出る時の音を鳴らす窓口
     */
    void Init(ID3D11Device* device, const ILobbyNetwork& network, ISoundPlayer& sound);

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


    /// @brief 右側の設定パネルが使っている幅（リリースビルドでは描かないので 0）
    float GetEditorPanelWidth() const { return m_editorPanels.GetPanelWidth(); }

    /**
       * @brief ロゴが画面外へ退場するアニメーションが完了したかどうかを判定する
       * @return true 退場完了 / false アニメーション中
       */
    /**
     * @brief 部屋の一覧を描く（部屋を選んでいる間だけ）
     * @param rooms 部屋の一覧（まだ届いていなければ空）
     * @param cursor 選んでいる行（0 = おまかせ、1〜ROOM_COUNT = 部屋）
     * @param isEntering 部屋に入る返事を待っているか
     */
    void DrawRoomList(const std::optional<std::array<RoomSummary, ROOM_COUNT>>& rooms, int cursor, bool isEntering);

    bool IsTransitionComplete() const;

    void SetupRematchAnimation();
};