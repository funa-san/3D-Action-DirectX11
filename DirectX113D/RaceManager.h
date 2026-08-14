#pragma once

#include <memory>

// 前方宣言
class CarController;
class StageManager;
struct TransformData;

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
};