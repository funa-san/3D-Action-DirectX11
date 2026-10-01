/**
 * @file RaceManager.h
 * @brief レースのルール（周回・ゴール・順位）を管理する
 * @details 演出とは切り離し、判定だけを行う。オンラインの着順はサーバーの結果に従う
 */
#pragma once
#include <memory>
#include <array>
#include <cstdint>
#include <DirectXMath.h>
#include "NetworkPacket.h"

class CarController;
class StageManager;
struct TransformData;
struct PacketRaceResult;

/// @brief レースの進行状態
enum class RaceState
{
    WaitSync,    ///< 導入演出・GOの時刻待ち
    Countdown,   ///< 3, 2, 1
    Go,          ///< GO!! 表示中（操作可能）
    Racing,      ///< レース中
    Finished,    ///< 誰かがゴールし、結果待ち
    Ranking,     ///< 結果表示中
    ResultSelect ///< 結果の後の選択画面
};

class RaceManager
{
public:
    static constexpr int TOTAL_LAPS = RACE_LAP_COUNT; ///< 周回数（サーバーと同じ値を使う）
    /**
     * @brief 初期化する
     * @param stageManager コース
     * @param carController 自車
     * @param allOffset 自車のワールド姿勢
     */
    void Init(StageManager* stageManager, CarController* carController, TransformData* allOffset);

    /// @brief 周回・ゴール・順位を1フレーム分更新する
    void Update();

    /// @brief 自車が道路上にいるか
    bool GetIsOnRoad() const;

    RaceState GetState() const { return m_currentState; }           ///< 現在の状態
    void SetState(RaceState state) { m_currentState = state; }      ///< 状態を変える
    float GetCountdownTimer() const { return m_countdownTimer; }    ///< 演出用タイマー
    void SetCountdownTimer(float time) { m_countdownTimer = time; } ///< 演出用タイマーを設定する

    /**
     * @brief GOの時刻を設定する（レースタイムの基準になる）
     * @param localMs NetworkClock 基準のローカル時刻
     */
    void SetRaceStartTime(uint32_t localMs) { m_raceStartMs = localMs; m_hasRaceStart = true; }

    /**
     * @brief 自車がゴールした瞬間かを取得し、知らせを消す
     * @return 初めて知ったなら true
     */
    bool ConsumeGoalEvent();

    uint32_t GetLocalFinishTimeMs() const { return m_localFinishTimeMs; }         ///< 自車のゴールタイム(ms)
    const std::array<int, 4>& GetFinalRanking() const { return m_finalRanking; } ///< 1位から順の何P（いなければ -1）
    const std::array<float, 4>& GetFinalTimes() const { return m_finalTimes; }   ///< 1位から順のタイム（未完走は -1）

private:
    static constexpr float FINISH_DISPLAY_SEC = 3.0f;   ///< ソロでゴールしてから結果を出すまで
    static constexpr float RANKING_DISPLAY_SEC = 10.0f; ///< 結果を表示する時間

    StageManager* m_pStageManager = nullptr;
    CarController* m_carController = nullptr; ///< 自車を動かす部品（持ち主は自車の GameObject）
    TransformData* m_pAllOffset = nullptr;

    RaceState m_currentState = RaceState::WaitSync;
    float m_countdownTimer = 2.99f;

    uint32_t m_raceStartMs = 0;       ///< GOのローカル時刻
    bool m_hasRaceStart = false;      ///< GOの時刻が決まったか
    uint32_t m_oldPosTimeMs = 0;      ///< 前回の位置を計算した時刻
    uint32_t m_localFinishTimeMs = 0; ///< 自車のゴールタイム
    bool m_hasGoalEvent = false;      ///< ゴールをまだ演出側に伝えていない

    std::array<float, 4> m_finalTimes = { -1.0f, -1.0f, -1.0f, -1.0f };
    std::array<int, 4> m_finalRanking = { -1, -1, -1, -1 };

    /**
     * @brief ゴールラインを0とした、今の周の進行度を求める
     * @param bumperPos フロントバンパーの位置
     * @param hintIdx 探索を始めるポイント
     */
    float GetRelativeProgress(const DirectX::XMFLOAT3& bumperPos, int hintIdx) const;

    /**
     * @brief ゴールラインを越えた瞬間を補間してゴールタイムを決める
     * @param isCrossingForward 今回ラインを前向きに越えたか
     * @param oldProg 前回の今の周の進行度
     * @param newProg 今回の今の周の進行度
     * @param maxIdx ポイントの総数
     * @param posTimeMs 今回の位置を計算した時刻
     */
    void DetectLocalFinish(bool isCrossingForward, float oldProg, float newProg, int maxIdx, uint32_t posTimeMs);

    void CalculateRankings();                             ///< 進行度から今の順位を求める
    void UpdateOnlineFinish();                            ///< オンライン: サーバーの結果を待って表示する
    void UpdateOfflineFinish(float dt);                   ///< ソロ: ゴールから少し待って結果を出す
    void ApplyRaceResult(const PacketRaceResult& result); ///< サーバーの着順を表示用の配列に移す
    void EnterRanking();                                  ///< 結果表示へ進む
    bool IsAnyoneFinished() const;                        ///< 誰かがゴールしたか
};