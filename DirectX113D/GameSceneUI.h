#pragma once
#include <d3d11.h>
#include <memory>
#include <string>
#include <DirectXMath.h>
#include "Sprite2D.h"

/**
 * @class GameSceneUI
 * @brief GameSceneの2D UIを統合管理するクラス
 * @details
 * スピードメーターやラップカウンターなどのUI要素の生成、更新、描画をカプセル化し、
 * GameSceneの肥大化を防ぎます。
 */
class GameSceneUI
{
private:
    std::unique_ptr<Sprite2D> m_speedSprite;     // スピードメーター用の統合スプライト
    std::unique_ptr<Sprite2D> m_lapSprite;       // ラップカウンター用の統合スプライト
    std::unique_ptr<Sprite2D> m_rankSprite;      // 順位表示用の統合スプライト
	std::unique_ptr<Sprite2D> m_countdownSprite; // カウントダウン用の統合スプライト
    std::unique_ptr<Sprite2D> m_goalSprite;      // GOAL画像用スプライト
    std::unique_ptr<Sprite2D> m_selectUISprite;  //
    // ランキング用のスプライト
    std::unique_ptr<Sprite2D> m_playerUISprite;
    std::unique_ptr<Sprite2D> m_rankingBarSprite;
    std::unique_ptr<Sprite2D> m_timeUISprite;

    // 描画用の状態を保持する変数
    int m_currentSpeedKmH = 0;
    int m_currentLap = 1;

    // ImGui調整＆JSON保存用の変数
    DirectX::XMFLOAT2 m_lapPos = { 100.0f, 50.0f };
    float m_lapScale = 0.5f;
    DirectX::XMFLOAT2 m_lapSlashOffset = { 150.0f, 0.0f }; // 「/」のズレ
    DirectX::XMFLOAT2 m_lapMaxOffset = { 240.0f, 0.0f };   // 「3」のズレ

    DirectX::XMFLOAT2 m_speedPos = { 1000.0f, 300.0f };
    float m_speedScale = 0.3f;
    float m_speedSpacing = 70.0f;

    DirectX::XMFLOAT2 m_rankPos = { 1100.0f, 50.0f }; // 順位UIの画面座標
    float m_rankScale = 0.5f;                         // 順位UIのスケール値

    DirectX::XMFLOAT2 m_countdownPos = { 640.0f, 360.0f }; ///< 画面中央（デフォルト）
    float m_countdownBaseScale = 1.0f;                     ///< カウントダウンの基本サイズ
    DirectX::XMFLOAT2 m_goOffset = { 200.0f, 0.0f };       ///< "GO!!"描画時専用のズレ補正

    // GOAL用の調整変数
    DirectX::XMFLOAT2 m_goalPos = { 640.0f, 360.0f };
    float m_goalScale = 1.0f;
    DirectX::XMFLOAT2 m_goalOffset = { 400.0f, 150.0f };

    // UI調整用のテスト再生（リプレイ）変数
    float m_testCountdownTimer = -2.0f;
    bool m_isTestPlaying = false;

    // GOAL UIのテスト再生用
    float m_testGoalTimer = -1.0f;
    bool m_isTestGoalPlaying = false;

    // ランキングUIのテスト表示用フラグ
    bool m_isTestRankingPlaying = false;

    // ランキングアニメーション用のタイマー
    float m_rankingAnimTimer = 0.0f;
    bool m_wasRanking = false;

    // バーの設定
    DirectX::XMFLOAT2 m_resultRankPos[4] = {
          { 640.0f, 220.0f },
          { 640.0f, 340.0f },
          { 640.0f, 460.0f },
          { 640.0f, 580.0f }
    };
    float m_resultBarScale = 1.0f;

    // プレイヤーアイコンの設定
    DirectX::XMFLOAT2 m_resultPlayerOffset[4] = {
        { -170.0f, 0.0f }, { -170.0f, 0.0f }, { -170.0f, 0.0f }, { -170.0f, 0.0f }
    };
    float m_resultPlayerScale[4] = { 0.7f, 0.7f, 0.7f, 0.7f };

    // タイム数字の設定
    DirectX::XMFLOAT2 m_resultTimeOffset[4] = {
        { 30.0f, 0.0f }, { 30.0f, 0.0f }, { 30.0f, 0.0f }, { 30.0f, 0.0f }
    };
    float m_resultTimeScale[4] = { 0.5f, 0.5f, 0.5f, 0.5f };
    float m_resultTimeSpacing[4] = { 35.0f, 35.0f, 35.0f, 35.0f };

    // UI選択画面の設定
    DirectX::XMFLOAT2 m_selectBasePos = { 640.0f, 360.0f };
    float m_selectSpacing = 150.0f;
    float m_selectScale = 1.0f;

    const std::string m_uiConfigPath = "Asset/Config/gamescene_ui.json"; // 保存先

    /**
     * @brief Lapcount.png から適切なUV座標を切り出して設定する内部関数
     */
    void SetLapUV(Sprite2D* sprite, int index);

    /**
     * @brief 
     */
    void SetSpeedUV(Sprite2D* sprite, int number);

    /**
     * @brief プレイヤー(1P〜4P)のUV座標を設定する
     */
    void SetPlayerUV(Sprite2D* sprite, int playerIndex);

    /**
     * @brief ランキングバー(1位〜4位)のUV座標を設定する
     */
    void SetRankingBarUV(Sprite2D* sprite, int rankIndex);

    /**
     * @brief タイムの数字(0〜9, コロン)のUV座標を設定する
     */
    void SetTimeUV(Sprite2D* sprite, char character);

    void SaveConfig();
    void LoadConfig();

public:
    GameSceneUI() = default;
    ~GameSceneUI() = default;

    /**
     * @brief UI全体の初期化とアセットのロードを行う
     * @param device DirectX11デバイス
     */
    void Init(ID3D11Device* device);

    /**
     * @brief UIのアニメーション用タイマー（テスト再生用）を更新する
     */
    void Update(float dt);

    /**
     * @brief プレイヤーの速度をもとにスピードメーターの表示を更新する
     * @param speedKmH 現在の時速
     */
    void UpdateSpeed(int speedKmH);

    /**
     * @brief プレイヤーの周回数をもとにラップカウンターの表示を更新する
     * @param currentLap 現在のラップ数（1〜3）
     */
    void UpdateLap(int currentLap);

    /**
     * @brief プレイヤーの順位をもとに順位UI（1位〜4位）の表示を更新する
     * @param rank 現在の順位（1〜4）
     */
    void UpdateRank(int rank);

    // ランキング専用のタイマー更新関数
    void UpdateRankingTimer(float dt, bool isRanking);

    /**
     * @brief すべてのUI要素を描画する
     * @note SpriteManager::Instance().Begin() と End() の間で呼んでください。
     */
    void Draw(int state);

    /**
     * @brief カウントダウンのUI状態を更新して描画する
    * @param state 現在のレース状態
    * @param timer カウントダウンの残り時間
    */
    void DrawCountdown(int state, float timer);

    /**
     * @brief ゴール時のUIアニメーションを描画する
     * @param timer ゴール後の残り時間（3.0秒〜0.0秒）
     */
    void DrawGoal(float timer);

    /**
     * @brief UI調整用のImGuiウィンドウを描画する
     */
    void DrawImGui();

    void DrawResultSelect(int cursorIndex);

    /**
     * @brief 画像を使ったランキング結果を描画する
     * @param finalRanking 1位〜4位のプレイヤーインデックス(0〜3)の配列
     * @param finalTimes   1位〜4位のゴールタイムの配列
     */
    void DrawRanking(const std::array<int, 4>& finalRanking, const std::array<float, 4>& finalTimes);
};