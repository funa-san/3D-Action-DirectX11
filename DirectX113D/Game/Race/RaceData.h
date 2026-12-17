/**
 * @file RaceData.h
 * @brief 1台分のレースの進み具合（周回・順位・完走）を持つ
 * @details 物理や入力から切り離し、レースの状態だけを扱う
 */
#pragma once
#include <cmath>
#include <cstdint>

class RaceData
{
public:
    /// @brief 初期状態に戻す
    void Init();

    /**
     * @brief 周回とラップタイムを1フレーム分更新する
     * @param isCrossingForward ゴールラインを前向きに越えたか
     * @param isCrossingBackward ゴールラインを後ろ向きに越えたか
     * @param currentProg 今の周の進行度
     * @param currentIndex 今いるポイント
     * @param goalIndex ゴールラインのポイント
     * @param maxIndex ポイントの総数
     * @param deltaTime 経過時間
     */
    void UpdateLap(bool isCrossingForward, bool isCrossingBackward, float currentProg, int currentIndex, int goalIndex, int maxIndex, float deltaTime);

    int GetCurrentLap() const { return m_currentLap; }           ///< 表示用の周回数
    int GetVirtualLap() const { return m_virtualLap; }           ///< 進行度の計算用の周回数（スタート位置で補正済み）
    float GetCurrentLapTime() const { return m_currentLapTime; } ///< 今の周の経過時間
    float GetBestLapTime() const { return m_bestLapTime; }       ///< ベストラップ

    float GetTotalProgress() const { return m_totalProgress; }            ///< スタートからの進行度
    void SetTotalProgress(float progress) { m_totalProgress = progress; } ///< スタートからの進行度を設定する

    int GetCurrentPointIndex() const { return m_currentPointIndex; }      ///< 今いるポイント
    void SetCurrentPointIndex(int index) { m_currentPointIndex = index; } ///< 今いるポイントを設定する

    int GetCurrentRank() const { return m_currentRank; }       ///< 今の順位
    void SetCurrentRank(int rank) { m_currentRank = rank; }    ///< 今の順位を設定する

    bool IsFinished() const { return m_isFinished; }             ///< 完走したか
    void SetFinished(bool finished) { m_isFinished = finished; } ///< 完走を設定する

    uint32_t GetFinishTimeMs() const { return m_finishTimeMs; }   ///< ゴールした時刻（物理の時計）
    void SetFinishTimeMs(uint32_t timeMs) { m_finishTimeMs = timeMs; } ///< ゴールした時刻を設定する

private:
    int m_currentLap = 0;             ///< 表示用の周回数
    int m_virtualLap = 0;             ///< 進行度の計算用の周回数
    float m_currentLapTime = 0.0f;    ///< 今の周の経過時間
    float m_bestLapTime = 9999.9f;    ///< ベストラップ
    bool m_passedHalfway = false;     ///< 中間地点を通過したか（ショートカット防止）
    bool m_hasStartedRace = false;    ///< スタートラインを越えたか
    float m_totalProgress = 0.0f;     ///< スタートからの進行度

    int m_currentPointIndex = 0;      ///< 今いるポイント
    int m_currentRank = 1;            ///< 今の順位
    bool m_isFinished = false;        ///< 完走したか
    uint32_t m_finishTimeMs = 0;      ///< ゴールした時刻（物理の時計。順位の並びに使う）
    bool m_isInitializedProg = false; ///< スタート位置の補正を済ませたか
};