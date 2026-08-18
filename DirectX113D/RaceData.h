#pragma once
#include <cmath>

/**
 * @class RaceData
 * @brief 車のレース進捗（順位、ラップ、タイム、完走状態）のみを管理するデータクラス
 * @details 物理演算や入力処理から切り離され、純粋なレースの進行状態を保持・更新します。
 */
class RaceData
{
private:
    int m_currentLap = 1;            // 現在の周回数
    int m_virtualLap = 0;            // 順位計算・同期用の仮想ラップ数
    float m_currentLapTime = 0.0f;   // 現在のラップの経過時間
    float m_bestLapTime = 9999.9f;   // ベストラップタイム
    bool m_passedHalfway = false;    // 中間地点を通過したかどうかの不正防止フラグ
    bool m_hasStartedRace = false;   // スタートラインを通過して計測を開始したか

    int m_currentPointIndex = 0;     // コース上の現在地のインデックス
    int m_currentRank = 1;           // 現在の順位（1〜4位）
    bool m_isFinished = false;       // レースを完走したかどうかのフラグ
    bool m_isRankLocked = false;     // ゴール後に順位を固定するかどうかのフラグ

    bool m_isInitializedProg = false; // スタート時の初期位置補正フラグ

public:
    /**
     * @brief レースデータを初期状態にリセットする
     */
    void Init();

    /**
     * @brief 毎フレームのラップタイム計測および周回判定を行う
     * @param isCrossingGoal ゴールラインを跨いだ瞬間かどうか
     * @param currentIndex 車が現在いるコースのインデックス
     * @param goalIndex ゴールラインのインデックス
     * @param maxIndex コースの総インデックス数
     * @param deltaTime 前フレームからの経過時間
     */
    void UpdateLap(bool isCrossingForward, bool isCrossingBackward, float currentProg, int currentIndex, int goalIndex, int maxIndex, float deltaTime);
 
    // --- ゲッター＆セッター ---

    int GetCurrentLap() const { return m_currentLap; }
    int GetVirtualLap() const { return m_virtualLap; }
    float GetCurrentLapTime() const { return m_currentLapTime; }
    float GetBestLapTime() const { return m_bestLapTime; }

    int GetCurrentPointIndex() const { return m_currentPointIndex; }
    void SetCurrentPointIndex(int index) { m_currentPointIndex = index; }

    int GetCurrentRank() const { return m_currentRank; }
    void SetCurrentRank(int rank) { m_currentRank = rank; }

    bool IsFinished() const { return m_isFinished; }
    void SetFinished(bool finished) { m_isFinished = finished; }

    // 順位ロックのゲッター＆セッター
    bool IsRankLocked() const { return m_isRankLocked; }
    void SetRankLocked(bool locked) { m_isRankLocked = locked; }
};