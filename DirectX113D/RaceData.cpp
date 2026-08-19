#include "RaceData.h"

void RaceData::Init()
{
    m_currentLap = 0;
    m_virtualLap = 0;
    m_currentLapTime = 0.0f;
    m_passedHalfway = false;
    m_hasStartedRace = false;
    m_currentPointIndex = 0;
    m_currentRank = 1;
    m_isFinished = false;
    m_isInitializedProg = false;
}


void RaceData::UpdateLap(bool isCrossingForward, bool isCrossingBackward, float currentProg, int currentIndex, int goalIndex, int maxIndex, float deltaTime) 
{
    if (maxIndex < 2) return;

    // スタート時の位置による「仮想ラップ」の初期化
    if (!m_isInitializedProg)
    {
        if (currentProg > maxIndex * 0.5f) {
            m_virtualLap = -1; // ゴール手前にいる車は -1 周目からスタート
        }
        else {
            m_virtualLap = 0;  // ゴール奥にいる車は 0 周目からスタート
        }
        m_isInitializedProg = true;
    }

    m_currentLapTime += deltaTime;

    // 仮想ラップの更新（バグの原因だったロック処理を削除し、純粋な数学的増減のみにする）
    if (isCrossingForward) m_virtualLap++;
    if (isCrossingBackward) m_virtualLap--;

    // コースのちょうど反対側の番号を計算
    int halfIndex = (goalIndex + (maxIndex / 2)) % maxIndex;

    // 中間地点の近くを通過したら、フラグを立てる
    int distToHalf = std::abs(currentIndex - halfIndex);
    if (distToHalf < 10 || distToHalf > maxIndex - 10) m_passedHalfway = true;

    // UI用の公式ラップ数の更新
    if (isCrossingForward)
    {
        if (!m_hasStartedRace)
        {
            m_currentLap = 1;
            m_currentLapTime = 0.0f;
            m_hasStartedRace = true;
        }
        else if (m_passedHalfway)
        {
            m_currentLap++;
            if (m_currentLapTime < m_bestLapTime) m_bestLapTime = m_currentLapTime;
            m_currentLapTime = 0.0f;
            m_passedHalfway = false;
        }
    }
}
