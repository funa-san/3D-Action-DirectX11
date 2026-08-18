#pragma once

#include <memory>

// 前方宣言
class CarController;
class StageManager;
struct TransformData;

/**
 * @brief レースの進行状態（同期待ち、カウントダウン、レース中など）
 */
enum class RaceState
{
    WaitSync,    ///< 他プレイヤーのロード（参加）待ち
    Countdown,   ///< 3, 2, 1 のカウントダウン中
    Go,          ///< GO!! 表示中（操作可能）
    Racing,      ///< 通常のレース中
    Finished     ///< ゴール後
};

/**
 * @class RaceManager
 * @brief レースの進行状況（ラップ判定、ダート判定など）のゲームロジックを管理するクラス
 * @details
 * 描画とは無関係にゲームのルール判定のみを独立して行えるようにします。
 */
class RaceManager
{
private:
    StageManager* m_pStageManager = nullptr;
    std::shared_ptr<CarController> m_carController;
    TransformData* m_pAllOffset = nullptr;

    RaceState m_currentState = RaceState::WaitSync; ///< 現在の進行状態
    float m_countdownTimer = 2.99f;                 ///< カウントダウン用タイマー

public:
    RaceManager() = default;
    ~RaceManager() = default;

    void Init(
        StageManager* stageManager,
        std::shared_ptr<CarController> carController,
        TransformData* allOffset
    );

    void Update();

    // 自車が現在ダート（道外）にいるかどうかを返す
    bool GetIsOnRoad() const;

    /**
     * @brief コースの進行度をもとに全員の順位を計算し、自車に適用する
     * @details
     * 自車と他車（NetworkCar）の現在通過ポイントインデックスを比較し、
     * 進行状況の差分から現在の順位（1位〜4位）をリアルタイムに決定します。
     */
    void CalculateRankings();

    // --- 状態管理用ゲッター＆セッター ---
    RaceState GetState() const { return m_currentState; }
    void SetState(RaceState state) { m_currentState = state; }

    float GetCountdownTimer() const { return m_countdownTimer; }
    void SetCountdownTimer(float time) { m_countdownTimer = time; }
};