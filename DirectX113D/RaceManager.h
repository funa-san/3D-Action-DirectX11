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
};