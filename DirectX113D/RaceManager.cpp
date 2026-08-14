#include "RaceManager.h"
#include "TimeManager.h"
#include "CarController.h"
#include "StageManager.h"
#include "TransformData.h"
#include "MultiplayerManager.h"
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
    DirectX::XMFLOAT3 oldBumperPos = m_carController->GetOldBumperPos(); // 過去の座標もバンパーを使う

    // ダート判定は車体中心で行う
    bool isOnRoad = m_pStageManager->IsOnRoad(carPos);
    m_carController->SetIsOnRoad(isOnRoad);

    // バンパーの「前回位置」と「今回位置」でゴールライン通過を判定
    bool isCrossing = m_pStageManager->CheckGoalLineCrossing(oldBumperPos, frontBumperPos);

    // 自車の前フレームのインデックスを取得
    int currentIdx = m_carController->GetCurrentPointIndex();

    // 進捗（インデックス）の判定も先端座標基準にする
    int closestIdx = m_pStageManager->GetClosestPointIndex(frontBumperPos, currentIdx);
    m_carController->SetCurrentPointIndex(closestIdx);

    int goalIdx = m_pStageManager->GetGoalLineIndex();
    int maxIdx = m_pStageManager->GetTotalPointsCount();

    float dt = TimeManager::Instance().GetDeltaTime();
    m_carController->UpdateLap(isCrossing, closestIdx, goalIdx, maxIdx, dt);

    // 次のフレームのために現在の座標を保存
    m_carController->SetOldPos(carPos);
    m_carController->SetOldBumperPos(frontBumperPos); // ★追加：次のフレーム用にバンパーも保存

    // 進捗が更新されたので、順位を計算する
    CalculateRankings();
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

    // 4つの頂点を受け取り、最大値の進行度を返す処理
    auto GetMaxProgress = [&](const std::array<DirectX::XMFLOAT3, 4>& corners, int hintIdx) -> float
    {
        float maxProg = -1.0f;
        for (const auto& corner : corners)
        {
            // ここでヒントを渡すことで、O(N)の全探索がO(1)の局所探索になり超高速化！
            float p = m_pStageManager->GetRaceProgress(corner, hintIdx);
            if (p > maxProg) maxProg = p;
        }
        return maxProg;
    };

    // 自車の進行度を取得
    int myCurrentIdx = m_carController->GetCurrentPointIndex();
    float myProgress = GetMaxProgress(m_carController->GetCarCorners(), myCurrentIdx);

    // 他車の進行度と比較して順位を決める
    int myRank = 1; // 最初は1位と仮定する

    // オンラインモードの時だけ他車と比較する
    if (MultiplayerManager::Instance().IsOnlineMode())
    {
        const auto& networkCars = MultiplayerManager::Instance().GetNetworkCars();
        uint8_t myId = MultiplayerManager::Instance().GetMyClientId();

        for (const auto& [id, carPtr] : networkCars)
        {
            // 他車の進行度も四隅の中で最も進んでいる値
            float radY = DirectX::XMConvertToRadians(carPtr->GetRotY());
            float s, c;
            DirectX::XMScalarSinCos(&s, &c, radY);

            float forwardX = s;
            float forwardZ = c;
            float rightX = c;
            float rightZ = -s;

            float lengthOffset = 70.0f; // CarControllerと合わせる
            float widthOffset = 35.0f;

            float cx = carPtr->GetPosX();
            float cy = 0.0f;
            float cz = carPtr->GetPosZ();

            // CarController側の定数を使用することで、マジックナンバーへの依存を解消
            float fl = forwardX * CarController::CAR_HALF_LENGTH;
            float fz = forwardZ * CarController::CAR_HALF_LENGTH;
            float rl = rightX * CarController::CAR_HALF_WIDTH;
            float rz = rightZ * CarController::CAR_HALF_WIDTH;

            // 他車の四隅の座標を計算
            std::array<DirectX::XMFLOAT3, 4> corners = {
                 DirectX::XMFLOAT3{ cx + fl - rl, cy, cz + fz - rz },
                 DirectX::XMFLOAT3{ cx + fl + rl, cy, cz + fz + rz },
                 DirectX::XMFLOAT3{ cx - fl - rl, cy, cz - fz - rz },
                 DirectX::XMFLOAT3{ cx - fl + rl, cy, cz - fz + rz }
            };

            // 他車は現状ヒントを持たないので -1 を渡す
            float otherProgress = GetMaxProgress(corners, -1);

            // 進行度の差分を計算
            float diff = otherProgress - myProgress;
            float halfMax = static_cast<float>(maxIdx) * 0.5f;

            // 周回遅れ・境界越えの判定
            if (diff > halfMax) {
                // 自分が勝っている
            }
            else if (diff < -halfMax) {
                // 相手が勝っている
                myRank++;
            }
            else if (diff > 0.0f) {
                // 相手が1ミリでも前に出ている
                myRank++;
            }
            else if (diff == 0.0f) {
                // 万が一ミリ単位まで完全同着ならIDで決める（同順位防止）
                if (id < myId) {
                    myRank++;
                }
            }
        }
    }

    // 計算した順位を自車にセット
    m_carController->SetCurrentRank(myRank);
}