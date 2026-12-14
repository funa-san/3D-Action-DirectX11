/**
 * @file RaceManager.h
 * @brief レースのルール（周回・ゴール・順位）を管理する
 * @details
 * 演出とは切り離し、判定だけを行う。オンラインの着順はサーバーの結果に従う。
 * 通信の窓口は知らない。他車とサーバーの結果は、シーンが集めて RaceJudgeInput で渡す。
 * コースと自車も、具体的なクラス（StageManager・CarController）ではなく IRaceCourse・IRaceCar だけを知る（偽物を渡してテストできる）
 */
#pragma once
#include <memory>
#include <array>
#include <cstdint>
#include <functional>
#include <span>
#include <DirectXMath.h>
#include "RaceRules.h"
#include "Domain/Race/RaceResult.h"

class IRaceCar;
class IRaceVehicle;
class IRaceCourse;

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

/// @brief 1フレームの判定に使う、自車以外の情報（通信の窓口からシーンが集めて渡す）
struct RaceJudgeInput
{
    float dt = 0.0f;                                ///< フレームの経過時間
    bool isOnline = false;                          ///< オンライン対戦中か（途中で切れたら、ソロと同じ終わり方になる）
    std::span<const IRaceVehicle* const> otherCars; ///< 他車（オンラインの時だけ）
    const RaceResult* serverResult = nullptr;       ///< サーバーが決めた着順（届くまでは null）
};

/**
 * @class RaceManager
 * @brief レースのルール（周回・ゴール・順位・状態の移り変わり）を判定する
 * @details
 * 演出・入力・シーンの切り替えは RaceFlowController が受け持ち、このクラスは判定だけを行う。
 * IRaceCourse と IRaceCar しか知らないので、DriftTests で偽物のコースと車を渡して、画面も通信も無しに確かめられる
 */
class RaceManager
{
public:
    static constexpr int TOTAL_LAPS = RACE_LAP_COUNT; ///< 周回数（サーバーと同じ値を使う）
    static constexpr size_t MAX_OTHER_CARS = MAX_RACE_PLAYERS - 1; ///< 他車の最大数（定員から自分を除いた数）

    /// @brief クライアントIDから、開始時点の並びで何P（0始まり）かを求める関数（並びにいなければ -1）
    using RaceSlotFinder = std::function<int(uint8_t clientId)>;

    /**
     * @brief 初期化する
     * @param course コースの形（StageManager。テストでは偽物のコース）
     * @param car 自車（CarController。テストでは偽物の車）
     * @param findRaceSlot サーバーの着順を何Pで表示するのに使う（ソロでは使わない）
     */
    void Init(IRaceCourse* course, IRaceCar* car, RaceSlotFinder findRaceSlot);

    /**
     * @brief 周回・ゴール・順位を1フレーム分更新する
     * @param input 他車とサーバーの結果
     */
    void Update(const RaceJudgeInput& input);

    /**
     * @brief 進行度から順位を求める（同じ進行度なら、IDの小さい方を上にする）
     * @details 引数だけで決まる（自車か他車か、オンラインかを知らない）
     * @param self 順位を求める車
     * @param others ほかの車
     * @return 1位から始まる順位
     */
    static int CalculateRank(const IRaceVehicle& self, std::span<const IRaceVehicle* const> others);

    /// @brief 自車が道路上にいるか
    bool GetIsOnRoad() const;

    /**
     * @brief ゴール後に自動で走る時に目指す地点（今いるポイントの少し先のコースの中心）
     * @return ワールド座標の X と Z
     */
    DirectX::XMFLOAT2 GetAutoDriveTarget() const;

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
    const IRaceCourse* GetCourse() const { return m_course; }                     ///< コースの形（ゴール後の自動運転が走る線を作るのに使う）
    const std::array<int, MAX_RACE_PLAYERS>& GetFinalRanking() const { return m_finalRanking; } ///< 1位から順の何P（いなければ -1）
    const std::array<float, MAX_RACE_PLAYERS>& GetFinalTimes() const { return m_finalTimes; }   ///< 1位から順のタイム（未完走は -1）

private:
    static constexpr float FINISH_DISPLAY_SEC = 3.0f;   ///< ソロでゴールしてから結果を出すまで
    static constexpr float RANKING_DISPLAY_SEC = 10.0f; ///< 結果を表示する時間
    static constexpr int AUTO_DRIVE_LOOKAHEAD_POINTS = 8; ///< 自動で走る時に、今いるポイントの何個先を目指すか

    IRaceCourse* m_course = nullptr; ///< コースの形（持ち主はシーン）
    IRaceCar* m_car = nullptr;       ///< 自車（持ち主は自車の GameObject）
    RaceSlotFinder m_findRaceSlot;            ///< IDから何Pかを求める

    RaceState m_currentState = RaceState::WaitSync; ///< 今の進行状態
    float m_countdownTimer = 2.99f;                 ///< 今の状態で使う残り時間（ソロのゴール後の待ち・結果の表示時間）

    uint32_t m_raceStartMs = 0;       ///< GOのローカル時刻
    bool m_hasRaceStart = false;      ///< GOの時刻が決まったか
    uint32_t m_oldPosTimeMs = 0;      ///< 前回の位置を計算した時刻
    uint32_t m_localFinishTimeMs = 0; ///< 自車のゴールタイム
    bool m_hasGoalEvent = false;      ///< ゴールをまだ演出側に伝えていない

    std::array<float, MAX_RACE_PLAYERS> m_finalTimes = { -1.0f, -1.0f, -1.0f, -1.0f }; ///< 着順ごとのタイム（秒。完走していなければ -1）
    std::array<int, MAX_RACE_PLAYERS> m_finalRanking = { -1, -1, -1, -1 };             ///< 着順ごとの何P（0始まり。いなければ -1）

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

    void CalculateRankings(std::span<const IRaceVehicle* const> others);        ///< 進行度から今の順位を求める
    void UpdateOnlineFinish(const RaceJudgeInput& input);                       ///< オンライン: サーバーの結果を待って表示する
    void UpdateOfflineFinish(float dt);                                         ///< ソロ: ゴールから少し待って結果を出す
    void ApplyRaceResult(const RaceResult& result);                             ///< サーバーの着順を表示用の配列に移す
    void EnterRanking();                                                        ///< 結果表示へ進む
    bool IsAnyoneFinished(std::span<const IRaceVehicle* const> others) const;   ///< 誰かがゴールしたか
};