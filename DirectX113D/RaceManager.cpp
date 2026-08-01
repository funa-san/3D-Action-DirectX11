#include "RaceManager.h"
#include "TimeManager.h"
#include "CarController.h"
#include "StageManager.h"
#include "TransformData.h"

void RaceManager::Init(StageManager* stageManager, std::shared_ptr<CarController> carController, TransformData* allOffset)
{
    m_pStageManager = stageManager;
    m_carController = carController;
    m_pAllOffset = allOffset;
}

void RaceManager::Update()
{
    if (!m_pStageManager || !m_carController || !m_pAllOffset) return;

    // 現在の座標を取得
    DirectX::XMFLOAT3 carPos = { m_pAllOffset->posX, m_pAllOffset->posY, m_pAllOffset->posZ };

    // ダート判定
    bool isOnRoad = m_pStageManager->IsOnRoad(carPos);
    m_carController->SetIsOnRoad(isOnRoad);

    // ラップ判定
    DirectX::XMFLOAT3 oldPos = m_carController->GetOldPos();
    bool isCrossing = m_pStageManager->CheckGoalLineCrossing(oldPos, carPos);

    int closestIdx = m_pStageManager->GetClosestPointIndex(carPos);
    int goalIdx = m_pStageManager->GetGoalLineIndex();
    int maxIdx = m_pStageManager->GetTotalPointsCount();

    // ラップの更新
    float dt = TimeManager::Instance().GetDeltaTime();
    m_carController->UpdateLap(isCrossing, closestIdx, goalIdx, maxIdx, dt);

    // 次のフレームのために現在の座標を保存
    m_carController->SetOldPos(carPos);
}

bool RaceManager::GetIsOnRoad() const
{
    if (!m_pStageManager || !m_pAllOffset) return true;
    DirectX::XMFLOAT3 carPos = { m_pAllOffset->posX, m_pAllOffset->posY, m_pAllOffset->posZ };
    return m_pStageManager->IsOnRoad(carPos);
}