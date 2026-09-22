#include "RaceManager.h"
#include "TimeManager.h"
#include "CarController.h"
#include "StageManager.h"
#include "TransformData.h"
#include "MultiplayerManager.h"
#include "IRaceVehicle.h"
#include "NetworkClock.h"

#include <algorithm>

void RaceManager::Init(StageManager* stageManager, std::shared_ptr<CarController> carController, TransformData* allOffset)
{
    m_pStageManager = stageManager;
    m_carController = carController;
    m_pAllOffset = allOffset;
}

float RaceManager::GetRelativeProgress(const DirectX::XMFLOAT3& bumperPos, int hintIdx) const
{
    if (!m_pStageManager) return 0.0f;

    const int maxIdx = m_pStageManager->GetTotalPointsCount();
    const float goalIdx = static_cast<float>(m_pStageManager->GetGoalLineIndex());

    float relProg = m_pStageManager->GetRaceProgress(bumperPos, hintIdx) - goalIdx;
    if (relProg < 0.0f) relProg += static_cast<float>(maxIdx);
    if (relProg >= static_cast<float>(maxIdx)) relProg -= static_cast<float>(maxIdx);
    return relProg;
}

void RaceManager::Update()
{
    if (!m_pStageManager || !m_carController || !m_pAllOffset) return;

    RaceData& raceData = m_carController->GetRaceData();
    const float dt = TimeManager::Instance().GetDeltaTime();

    const DirectX::XMFLOAT3 carPos = { m_pAllOffset->posX, m_pAllOffset->posY, m_pAllOffset->posZ };
    const DirectX::XMFLOAT3 frontBumperPos = m_carController->GetFrontBumperPos();
    const DirectX::XMFLOAT3 oldBumperPos = m_carController->GetOldBumperPos();
    const uint32_t posTimeMs = m_carController->GetPhysicsTimeMs();

    m_carController->SetIsOnRoad(m_pStageManager->IsOnRoad(carPos));

    const int goalIdx = m_pStageManager->GetGoalLineIndex();
    const int maxIdx = m_pStageManager->GetTotalPointsCount();
    const int currentIdx = raceData.GetCurrentPointIndex();

    const float oldProg = GetRelativeProgress(oldBumperPos, currentIdx);
    const float newProg = GetRelativeProgress(frontBumperPos, currentIdx);

    // 進行度の大きなジャンプでゴールラインの通過を判定する（物理演算に依存しない）
    const bool isCrossingForward = (oldProg > maxIdx * 0.8f && newProg < maxIdx * 0.2f);
    const bool isCrossingBackward = (oldProg < maxIdx * 0.2f && newProg > maxIdx * 0.8f);

    const int closestIdx = m_pStageManager->GetClosestPointIndex(frontBumperPos, currentIdx);
    raceData.SetCurrentPointIndex(closestIdx);
    raceData.UpdateLap(isCrossingForward, isCrossingBackward, newProg, closestIdx, goalIdx, maxIdx, dt);

    // 進行度はここで1回だけ求め、順位計算と送信で使い回す
    if (maxIdx > 0)
    {
        raceData.SetTotalProgress(static_cast<float>(raceData.GetVirtualLap()) + newProg / static_cast<float>(maxIdx));
    }

    DetectLocalFinish(isCrossingForward, oldProg, newProg, maxIdx, posTimeMs);

    m_carController->SetOldPos(carPos);
    m_carController->SetOldBumperPos(frontBumperPos);
    m_oldPosTimeMs = posTimeMs;

    if (m_currentState != RaceState::WaitSync && m_currentState != RaceState::Ranking)
    {
        CalculateRankings();
    }

    if (m_currentState == RaceState::Racing || m_currentState == RaceState::Finished)
    {
        if (MultiplayerManager::Instance().IsOnlineMode())
        {
            UpdateOnlineFinish();
        }
        else
        {
            UpdateOfflineFinish(dt);
        }
    }
    else if (m_currentState == RaceState::Ranking)
    {
        m_countdownTimer -= dt;
        if (m_countdownTimer <= 0.0f)
        {
            m_currentState = RaceState::ResultSelect;
        }
    }

    // ゴール後はAIが走れるよう、少し先の目標地点を渡す
    if (raceData.IsFinished())
    {
        const DirectX::XMFLOAT3 targetPos = m_pStageManager->GetCenterPoint(raceData.GetCurrentPointIndex() + 8);
        if (auto strategy = m_carController->GetInputStrategy())
        {
            strategy->SetTarget(targetPos.x, targetPos.z);
        }
    }
}

void RaceManager::DetectLocalFinish(bool isCrossingForward, float oldProg, float newProg, int maxIdx, uint32_t posTimeMs)
{
    RaceData& raceData = m_carController->GetRaceData();

    if (!isCrossingForward || raceData.IsFinished() || !m_hasRaceStart) return;
    if (m_currentState != RaceState::Racing && m_currentState != RaceState::Finished) return;
    if (raceData.GetCurrentLap() <= TOTAL_LAPS) return;

    // ラインを越えた瞬間を前回と今回の位置の間で補間する
    // フレームの区切りでタイムを決めると、フレームレートの違いで最大1フレーム分の差が出る
    const float distBefore = static_cast<float>(maxIdx) - oldProg; // 前回の位置からラインまで
    const float distAfter = newProg;                               // ラインから今回の位置まで
    const float total = distBefore + distAfter;
    const float fraction = (total > 0.0f) ? std::clamp(distBefore / total, 0.0f, 1.0f) : 1.0f;

    // 時刻は32bitで一周するので、大小ではなく差分で前後を判定する
    const int32_t stepMs = static_cast<int32_t>(posTimeMs - m_oldPosTimeMs);

    uint32_t crossMs = posTimeMs;
    if (m_oldPosTimeMs != 0 && stepMs > 0)
    {
        crossMs = m_oldPosTimeMs + static_cast<uint32_t>(static_cast<float>(stepMs) * fraction);
    }

    raceData.SetFinished(true);
    m_localFinishTimeMs = static_cast<uint32_t>(std::max(0, static_cast<int32_t>(crossMs - m_raceStartMs)));
    m_hasGoalEvent = true;
}

bool RaceManager::ConsumeGoalEvent()
{
    const bool hasEvent = m_hasGoalEvent;
    m_hasGoalEvent = false;
    return hasEvent;
}

bool RaceManager::GetIsOnRoad() const
{
    if (!m_pStageManager || !m_pAllOffset) return true;

    const DirectX::XMFLOAT3 carPos = { m_pAllOffset->posX, m_pAllOffset->posY, m_pAllOffset->posZ };
    return m_pStageManager->IsOnRoad(carPos);
}

void RaceManager::CalculateRankings()
{
    RaceData& raceData = m_carController->GetRaceData();

    // ゴールしたら順位を固定する
    if (raceData.IsRankLocked()) return;
    if (raceData.IsFinished())
    {
        raceData.SetRankLocked(true);
        return;
    }

    // 自車と他車を区別せず並べる（最大4台なのでヒープ確保しない）
    std::array<const IRaceVehicle*, 4> vehicles{};
    int vehicleCount = 0;
    vehicles[vehicleCount++] = m_carController.get();

    const auto& net = MultiplayerManager::Instance();
    if (net.IsOnlineMode())
    {
        for (const auto& [id, car] : net.GetNetworkCars())
        {
            if (vehicleCount >= static_cast<int>(vehicles.size())) break;
            vehicles[vehicleCount++] = car.get();
        }
    }

    // 各車が自分で計算した進行度で比べる
    // 他車の位置から毎フレーム推測するより軽く、端末ごとの食い違いも起きにくい
    const float myProgress = vehicles[0]->GetRaceProgress();
    const uint8_t myId = vehicles[0]->GetId();
    int myRank = 1;

    for (int i = 1; i < vehicleCount; ++i)
    {
        const float otherProgress = vehicles[i]->GetRaceProgress();
        if (otherProgress > myProgress || (otherProgress == myProgress && vehicles[i]->GetId() < myId))
        {
            ++myRank;
        }
    }

    raceData.SetCurrentRank(myRank);
}

void RaceManager::UpdateOnlineFinish()
{
    // 誰かがゴールしたら「結果待ち」にする
    if (m_currentState == RaceState::Racing && IsAnyoneFinished())
    {
        m_currentState = RaceState::Finished;
    }

    // 着順はサーバーが確定する。届いたら全員が同じ結果を表示する
    const auto& result = MultiplayerManager::Instance().GetRaceResult();
    if (!result) return;

    ApplyRaceResult(*result);
    EnterRanking();
}

void RaceManager::UpdateOfflineFinish(float dt)
{
    if (!m_carController->GetRaceData().IsFinished()) return;

    if (m_currentState == RaceState::Racing)
    {
        m_currentState = RaceState::Finished;
        m_countdownTimer = FINISH_DISPLAY_SEC;
    }

    m_countdownTimer -= dt;
    if (m_countdownTimer > 0.0f) return;

    // ソロは自分だけなので、そのまま1位で確定する
    m_finalRanking.fill(-1);
    m_finalTimes.fill(-1.0f);
    m_finalRanking[0] = 0;
    m_finalTimes[0] = static_cast<float>(m_localFinishTimeMs) / 1000.0f;

    EnterRanking();
}

void RaceManager::ApplyRaceResult(const PacketRaceResult& result)
{
    m_finalRanking.fill(-1);
    m_finalTimes.fill(-1.0f);

    const auto& net = MultiplayerManager::Instance();
    int rank = 0;

    for (int i = 0; i < result.entryCount && rank < static_cast<int>(m_finalRanking.size()); ++i)
    {
        const RaceResultEntry entry = result.entries[i];

        // 何Pかは開始時点の並びで決める（途中で誰かが抜けてもずれない）
        const int slot = net.GetRaceSlot(entry.clientId);
        if (slot < 0) continue;

        m_finalRanking[rank] = slot;
        if (entry.finishTimeMs != DNF_TIME_MS)
        {
            m_finalTimes[rank] = static_cast<float>(entry.finishTimeMs) / 1000.0f;
        }
        ++rank;
    }
}

void RaceManager::EnterRanking()
{
    m_currentState = RaceState::Ranking;
    m_countdownTimer = RANKING_DISPLAY_SEC;
}

bool RaceManager::IsAnyoneFinished() const
{
    if (m_carController->GetRaceData().IsFinished()) return true;

    for (const auto& [id, car] : MultiplayerManager::Instance().GetNetworkCars())
    {
        if (car->IsFinished()) return true;
    }
    return false;
}