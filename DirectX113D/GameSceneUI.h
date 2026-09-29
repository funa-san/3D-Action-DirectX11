#pragma once
#include <d3d11.h>
#include <array>
#include <memory>
#include <string>
#include <DirectXMath.h>

#include "Sprite2D.h"
#include "GameSceneUILayout.h"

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
    std::unique_ptr<Sprite2D> m_selectUISprite;
    // ランキング用のスプライト
    std::unique_ptr<Sprite2D> m_playerUISprite;
    std::unique_ptr<Sprite2D> m_rankingBarSprite;
    std::unique_ptr<Sprite2D> m_timeUISprite;

    // 描画用の状態を保持する変数
    int m_currentSpeedKmH = 0;
    int m_currentLap = 1;

    // ImGuiで調整しJSONへ保存するレイアウト値
    GameSceneUILayout m_layout;

    // UI調整用のテスト再生（プレビュー）状態
    // 描画側が参照するため、エディタではなくこちらが保持する
    float m_testCountdownTimer = -2.0f;
    bool m_isTestPlaying = false;
    float m_testGoalTimer = -1.0f;
    bool m_isTestGoalPlaying = false;
    bool m_isTestRankingPlaying = false;

    // ランキングアニメーション用のタイマー
    float m_rankingAnimTimer = 0.0f;
    bool m_wasRanking = false;
    std::array<bool, 4> m_rankingSePlayed{}; ///< 各順位のバーのSEを鳴らしたか（ランキングに入るたびに戻す）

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


    void DrawResultSelect(int cursorIndex);

    /**
     * @brief 画像を使ったランキング結果を描画する
     * @param finalRanking 1位〜4位のプレイヤーインデックス(0〜3)の配列
     * @param finalTimes   1位〜4位のゴールタイムの配列
     */
    void DrawRanking(const std::array<int, 4>& finalRanking, const std::array<float, 4>& finalTimes);

    /**
    * @brief レイアウト値への参照を取得する（エディタからの調整用）
    */
    GameSceneUILayout& GetLayout() { return m_layout; }

    /**
     * @brief 現在のレイアウト値をJSONへ保存する
     */
    void SaveLayout() const { m_layout.Save(m_uiConfigPath); }

    // --- プレビュー再生（エディタからの要求を受ける） ---
    void StartCountdownPreview();
    void StartGoalPreview();
    void ToggleRankingPreview();
    bool IsRankingPreviewActive() const { return m_isTestRankingPlaying; }
};