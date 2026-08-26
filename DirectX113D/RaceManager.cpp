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


float RaceManager::GetRelativeProgress(const DirectX::XMFLOAT3& bumperPos, int hintIdx) const
{
    if (!m_pStageManager) return 0.0f;
    int maxIdx = m_pStageManager->GetTotalPointsCount();
    float goalIdxFloat = static_cast<float>(m_pStageManager->GetGoalLineIndex());

    float rawProg = m_pStageManager->GetRaceProgress(bumperPos, hintIdx);
    float relProg = rawProg - goalIdxFloat;

    if (relProg < 0.0f) relProg += static_cast<float>(maxIdx);
    if (relProg >= static_cast<float>(maxIdx)) relProg -= static_cast<float>(maxIdx);
    return relProg;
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

    int currentIdx = m_carController->GetRaceData().GetCurrentPointIndex();

    float oldProg = GetRelativeProgress(oldBumperPos, currentIdx);
    float newProg = GetRelativeProgress(frontBumperPos, currentIdx);

    // 進捗のジャンプを用いて物理演算に依存しない確実なゴール判定を行う
    bool isCrossingForward = (oldProg > maxIdx * 0.8f && newProg < maxIdx * 0.2f);
    bool isCrossingBackward = (oldProg < maxIdx * 0.2f && newProg > maxIdx * 0.8f);

    int closestIdx = m_pStageManager->GetClosestPointIndex(frontBumperPos, currentIdx);
    m_carController->GetRaceData().SetCurrentPointIndex(closestIdx);

    float dt = TimeManager::Instance().GetDeltaTime();
    // レース中およびゴール待ち中はタイマーを進める
    if (m_currentState == RaceState::Racing || m_currentState == RaceState::Finished)
    {
        m_raceTimer += dt;
    }
    m_carController->GetRaceData().UpdateLap(isCrossingForward, isCrossingBackward, newProg, closestIdx, goalIdx, maxIdx, dt);

    m_carController->SetOldPos(carPos);
    m_carController->SetOldBumperPos(frontBumperPos);

    // レース中のリアルタイム順位計算
    if (m_currentState != RaceState::WaitSync && m_currentState != RaceState::Ranking)
    {
        CalculateRankings();
    }

    // 完走判定とランキングへの状態遷移ロジック
    if (m_currentState == RaceState::Racing || m_currentState == RaceState::Finished)
    {
        bool isAnyoneFinished = false;
        bool isEveryoneFinished = true;
        int activePlayerCount = 1; // 自分は必ずいる

        // 自車のチェック
        if (m_carController->GetRaceData().IsFinished())
        {
            isAnyoneFinished = true;
            // 初めてゴール判定された瞬間のタイムを記録する
            if (m_finishTimes.find(m_carController->GetId()) == m_finishTimes.end())
            {
                m_finishTimes[m_carController->GetId()] = m_raceTimer;
            }
        }
        else
        {
            isEveryoneFinished = false;
        }

        // 他車のチェック
        if (MultiplayerManager::Instance().IsOnlineMode())
        {
            for (const auto& [id, carPtr] : MultiplayerManager::Instance().GetNetworkCars())
            {
                activePlayerCount++;
                if (carPtr->IsFinished())
                {
                    isAnyoneFinished = true;
                    // 他車がゴールした瞬間のタイムを記録する
                    float networkTime = carPtr->GetFinishTime();
                    if (networkTime > 0.0f)
                    {
                        m_finishTimes[id] = networkTime;
                    }
                }
                else
                {
                    isEveryoneFinished = false;
                }
            }
        }

        // 1位がゴールしたらタイマー起動
        // Racing状態で誰かがゴールしたら Finished に遷移し、タイマーを30秒にセット
        if (isAnyoneFinished && m_currentState == RaceState::Racing)
        {
            // ※もし自分がゴールしていなくても、誰かがゴールすればタイマーは進む
            // m_countdownTimer をここでは30秒のタイムリミットとして流用する
            m_countdownTimer = 30.0f;
            m_currentState = RaceState::Finished;
        }

        // ランキング画面への移行判定
        if (m_currentState == RaceState::Finished)
        {
            m_countdownTimer -= dt;

            // 全員ゴールした場合は、余韻の演出時間(3.0秒)に合わせてタイマーを短縮する
            if (isEveryoneFinished && m_countdownTimer > 3.0f)
            {
                m_countdownTimer = 3.0f;
            }

            // タイマーが0.0f以下になったらランキングを確定させる
            if (m_countdownTimer <= 0.0f)
            {
                FinalizeRankings();
                m_currentState = RaceState::Ranking;
                m_countdownTimer = 10.0f; // ランキングを10秒間表示するためのタイマーをセット
            }

            // ランキング画面を10秒経過で選択画面へ移行させる
            if (m_currentState == RaceState::Ranking)
            {
                m_countdownTimer -= dt;
                if (m_countdownTimer <= 0.0f)
                {
                    m_currentState = RaceState::ResultSelect;
                }
            }
        }
    }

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

// ランキング確定処理
void RaceManager::FinalizeRankings()
{
    // 初期化
    m_finalRanking.fill(-1);
    m_finalTimes.fill(-1.0f);

    if (!m_pStageManager || !m_carController) return;

    int maxIdx = m_pStageManager->GetTotalPointsCount();
    float goalIdxFloat = static_cast<float>(m_pStageManager->GetGoalLineIndex());

    auto GetRelativeProgress = [&](DirectX::XMFLOAT3 bumperPos, int hintIdx) -> float
        {
            float rawProg = m_pStageManager->GetRaceProgress(bumperPos, hintIdx);
            float relProg = rawProg - goalIdxFloat;
            if (relProg < 0.0f) relProg += static_cast<float>(maxIdx);
            if (relProg >= static_cast<float>(maxIdx)) relProg -= static_cast<float>(maxIdx);
            return relProg;
        };

    // 順位付けするためのテンポラリ構造体
    struct VehicleData {
        uint8_t id;
        float totalProgress;
    };
    std::vector<VehicleData> vdList;

    // 自車のデータを追加
    {
        int currentIdx = m_carController->GetRaceData().GetCurrentPointIndex();
        DirectX::XMFLOAT3 bumperPos = m_carController->GetFrontBumperPos();
        float prog = GetRelativeProgress(bumperPos, currentIdx);
        float total = (m_carController->GetVirtualLap() * maxIdx) + prog;
        vdList.push_back({ m_carController->GetId(), total });
    }

    // 他車のデータを追加
    if (MultiplayerManager::Instance().IsOnlineMode())
    {
        for (const auto& [id, carPtr] : MultiplayerManager::Instance().GetNetworkCars())
        {
            DirectX::XMFLOAT3 bumperPos = carPtr->GetFrontBumperPos();
            float prog = GetRelativeProgress(bumperPos, -1);
            float total = (carPtr->GetVirtualLap() * maxIdx) + prog;
            vdList.push_back({ carPtr->GetId(), total });
        }
    }

    // 進捗が大きい順にソート（同値の場合はIDが若い方が優先）
    std::sort(vdList.begin(), vdList.end(), [](const VehicleData& a, const VehicleData& b) {
        if (a.totalProgress == b.totalProgress) return a.id < b.id;
        return a.totalProgress > b.totalProgress;
        });

    // 確定した順番を m_finalRanking に登録
    for (size_t i = 0; i < vdList.size() && i < 4; ++i)
    {
        // プレイヤーID
        int playerIndex = 0; // デフォルトは1P(オフライン時)

        if (MultiplayerManager::Instance().IsOnlineMode())
        {
            const auto& roomPlayers = MultiplayerManager::Instance().GetPlayersInRoom();
            auto it = std::find(roomPlayers.begin(), roomPlayers.end(), vdList[i].id);
            if (it != roomPlayers.end())
            {
                playerIndex = static_cast<int>(std::distance(roomPlayers.begin(), it));
            }
        }

        m_finalRanking[i] = playerIndex;
        // ゴールしていればタイムを記録、未完走は-1.0fのまま
        if (m_finishTimes.find(vdList[i].id) != m_finishTimes.end())
        {
            m_finalTimes[i] = m_finishTimes[vdList[i].id];
        }
    }
}