#include "RaceManager.h"
#include "TimeManager.h"
#include "CarController.h"
#include "StageManager.h"
#include "TransformData.h"
#include "MultiplayerManager.h"
#include "IRaceVehicle.h"
#include <algorithm> 

void RaceManager::Init(StageManager* stageManager, std::shared_ptr<CarController> carController, TransformData* allOffset)
{
    m_pStageManager = stageManager;
    m_carController = carController;
    m_pAllOffset = allOffset;
}

void RaceManager::Update()
{
    if (!m_pStageManager || !m_carController || !m_pAllOffset) return;

    DirectX::XMFLOAT3 carPos = { m_pAllOffset->posX, m_pAllOffset->posY, m_pAllOffset->posZ };
    DirectX::XMFLOAT3 frontBumperPos = m_carController->GetFrontBumperPos();
    DirectX::XMFLOAT3 oldBumperPos = m_carController->GetOldBumperPos();

    bool isOnRoad = m_pStageManager->IsOnRoad(carPos);
    m_carController->SetIsOnRoad(isOnRoad);

    int goalIdx = m_pStageManager->GetGoalLineIndex();
    int maxIdx = m_pStageManager->GetTotalPointsCount();
    float goalIdxFloat = static_cast<float>(goalIdx);

    // 進行度をゴールラインを 0.0 とした相対距離に変換するラムダ関数
    auto GetRelativeProgress = [&](DirectX::XMFLOAT3 bumperPos, int hintIdx) -> float
        {
            float rawProg = m_pStageManager->GetRaceProgress(bumperPos, hintIdx);
            float relProg = rawProg - goalIdxFloat;

            if (relProg < 0.0f) relProg += static_cast<float>(maxIdx);
            if (relProg >= static_cast<float>(maxIdx)) relProg -= static_cast<float>(maxIdx);
            return relProg;
        };

    int currentIdx = m_carController->GetRaceData().GetCurrentPointIndex();

    float oldProg = GetRelativeProgress(oldBumperPos, currentIdx);
    float newProg = GetRelativeProgress(frontBumperPos, currentIdx);

    // 進捗のジャンプを用いて物理演算に依存しない確実なゴール判定を行う
    bool isCrossingForward = (oldProg > maxIdx * 0.8f && newProg < maxIdx * 0.2f);
    bool isCrossingBackward = (oldProg < maxIdx * 0.2f && newProg > maxIdx * 0.8f);

    int closestIdx = m_pStageManager->GetClosestPointIndex(frontBumperPos, currentIdx);
    m_carController->GetRaceData().SetCurrentPointIndex(closestIdx);

    float dt = TimeManager::Instance().GetDeltaTime();
    m_carController->GetRaceData().UpdateLap(isCrossingForward, isCrossingBackward, newProg, closestIdx, goalIdx, maxIdx, dt);

    m_carController->SetOldPos(carPos);
    m_carController->SetOldBumperPos(frontBumperPos);

    CalculateRankings();

    // 完走した場合はAI操作に切り替えるためのターゲット座標を流し込む
    if (m_carController->GetRaceData().IsFinished())
    {
        int targetIdx = m_carController->GetRaceData().GetCurrentPointIndex() + 8;
        DirectX::XMFLOAT3 targetPos = m_pStageManager->GetCenterPoint(targetIdx);

        if (auto strategy = m_carController->GetInputStrategy()) {
            strategy->SetTarget(targetPos.x, targetPos.z);
        }
    }
}

bool RaceManager::GetIsOnRoad() const
{
    if (!m_pStageManager || !m_pAllOffset) return true;
    DirectX::XMFLOAT3 carPos = { m_pAllOffset->posX, m_pAllOffset->posY, m_pAllOffset->posZ };
    return m_pStageManager->IsOnRoad(carPos);
}

void RaceManager::CalculateRankings()
{
    if (!m_pStageManager || !m_carController) return;

    int maxIdx = m_pStageManager->GetTotalPointsCount();
    if (maxIdx == 0) return;

    // 順位が確定（ロック）されている場合は計算をスキップ
    if (m_carController->GetRaceData().IsRankLocked()) return;
    if (m_carController->GetRaceData().IsFinished())
    {
        m_carController->GetRaceData().SetRankLocked(true);
        return;
    }

    float goalIdxFloat = static_cast<float>(m_pStageManager->GetGoalLineIndex());

    auto GetRelativeProgress = [&](DirectX::XMFLOAT3 bumperPos, int hintIdx) -> float
        {
            float rawProg = m_pStageManager->GetRaceProgress(bumperPos, hintIdx);
            float relProg = rawProg - goalIdxFloat;
            if (relProg < 0.0f) relProg += static_cast<float>(maxIdx);
            if (relProg >= static_cast<float>(maxIdx)) relProg -= static_cast<float>(maxIdx);
            return relProg;
        };

    // IRaceVehicle インターフェースを利用し、自車・他車を区別せずリストアップ
    std::vector<IRaceVehicle*> allVehicles;
    allVehicles.push_back(m_carController.get());

    if (MultiplayerManager::Instance().IsOnlineMode())
    {
        for (const auto& [id, carPtr] : MultiplayerManager::Instance().GetNetworkCars())
        {
            allVehicles.push_back(carPtr.get());
        }
    }

    // 自車の総走行距離（ラップ数 × コース長 ＋ 現在の進行度）を計算
    int myCurrentIdx = m_carController->GetRaceData().GetCurrentPointIndex();
    DirectX::XMFLOAT3 myBumperPos = m_carController->GetFrontBumperPos();
    float myProgress = GetRelativeProgress(myBumperPos, myCurrentIdx);
    float myTotalProgress = (m_carController->GetVirtualLap() * maxIdx) + myProgress;

    uint8_t myId = m_carController->GetId();
    int myRank = 1;

    // ポリモーフィズムを活用して全車両の総走行距離を統一ロジックで比較
    for (auto* vehicle : allVehicles)
    {
        if (vehicle->GetId() == myId) continue; // 自分自身との比較はスキップ

        DirectX::XMFLOAT3 otherBumper = vehicle->GetFrontBumperPos();
        float otherProgress = GetRelativeProgress(otherBumper, -1);
        float otherTotalProgress = (vehicle->GetVirtualLap() * maxIdx) + otherProgress;

        float diff = otherTotalProgress - myTotalProgress;

        if (diff > 0.0f) {
            myRank++; // 相手の方が進んでいれば順位を下げる
        }
        else if (diff == 0.0f) {
            if (vehicle->GetId() < myId) myRank++; // 距離が完全同値の場合はIDで同着を回避
        }
    }

    m_carController->GetRaceData().SetCurrentRank(myRank);
}