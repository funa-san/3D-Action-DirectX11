#pragma once

#include <memory>
#include <array>
#include <unordered_map>
#include <DirectXMath.h>

// 前方宣言
class CarController;
class StageManager;
struct TransformData;

/**
 * @brief レースの進行状態（同期待ち、カウントダウン、レース中など）
 */
enum class RaceState
{
    WaitSync,    ///< 他プレイヤーのロード（参加）待ち
    Countdown,   ///< 3, 2, 1 のカウントダウン中
    Go,          ///< GO!! 表示中（操作可能）
    Racing,      ///< 通常のレース中
    Finished,    ///< 自車がゴール後（他の人のゴール待ち）
    Ranking,     ///< 全員ゴール or タイムアップでランキング結果表示中
    ResultSelect ///< ランキング表示後の「次へ」選択画面
};

/**
 * @class RaceManager
 * @brief レースの進行状況（ラップ判定、ダート判定など）のゲームロジックを管理するクラス
 * @details
 * 描画とは無関係にゲームのルール判定のみを独立して行えるようにします。
 */
class RaceManager
{
private:
    StageManager* m_pStageManager = nullptr;                ///< ステージ管理クラスのポインタ
    std::shared_ptr<CarController> m_carController;         ///< 自車のコントローラー
    TransformData* m_pAllOffset = nullptr;                  ///< 空間全体のオフセットデータ

    RaceState m_currentState = RaceState::WaitSync;         ///< 現在のレース進行状態
    float m_countdownTimer = 2.99f;                         ///< カウントダウン等に使用する汎用タイマー

    float m_raceTimer = 0.0f;                               ///< レース経過時間計測用タイマー
    std::unordered_map<uint8_t, float> m_finishTimes;       ///< 各プレイヤーのゴールタイム
    std::array<float, 4> m_finalTimes = { -1.0f, -1.0f, -1.0f, -1.0f }; ///< 最終的なタイム（1位〜4位）
    std::array<int, 4> m_finalRanking = { -1, -1, -1, -1 };             ///< 最終的な順位（1位〜4位）

    /**
     * @brief ゴールラインを基準としたコース上の相対的な進行度を計算する
     * @param bumperPos 計算対象となる車のフロントバンパーのワールド座標
     * @param hintIdx 現在通過していると思われるポイントのインデックス
     * @return float ゴールラインを 0.0 とした、コース全長に対する相対進行度
     */
    float GetRelativeProgress(const DirectX::XMFLOAT3& bumperPos, int hintIdx) const;

    /**
     * @brief 全プレイヤーのランキングとタイムを確定し、結果保存用配列に格納する
     */
    void FinalizeRankings();
public:
    /**
      * @brief デフォルトコンストラクタ
      */
    RaceManager() = default;

    /**
     * @brief デストラクタ
     */
    ~RaceManager() = default;

    /**
     * @brief レースマネージャーの初期化を行う
     * @param stageManager ステージ管理クラスのポインタ
     * @param carController 自車のコントローラー
     * @param allOffset 全体のオフセットデータ
     */
    void Init(
        StageManager* stageManager,
        std::shared_ptr<CarController> carController,
        TransformData* allOffset
    );

    /**
     * @brief 毎フレームのレース状況の更新、タイム計測、順位計算を行う
     */
    void Update();

    /**
     * @brief 自車が現在ダート（道外）にいるかどうかを判定する
     * @return true 道の上（オンロード）にいる
     * @return false 道の外（ダート）にいる
     */
    bool GetIsOnRoad() const;

    /**
     * @brief コースの進行度をもとに全員の順位を計算し、自車に適用する
     * @details 自車と他車（NetworkCar）の現在通過ポイントインデックスを比較し、
     * 進行状況の差分から現在の順位（1位〜4位）をリアルタイムに決定します。
     */
    void CalculateRankings();

    // --- 状態管理用ゲッター＆セッター ---

    /**
     * @brief 現在のレース進行状態を取得する
     * @return RaceState 現在のステート
     */
    RaceState GetState() const { return m_currentState; }

    /**
     * @brief レース進行状態を設定する
     * @param state 設定するステート
     */
    void SetState(RaceState state) { m_currentState = state; }

    /**
     * @brief カウントダウンタイマーの現在値を取得する
     * @return float タイマーの残り時間
     */
    float GetCountdownTimer() const { return m_countdownTimer; }

    /**
     * @brief カウントダウンタイマーの時間を設定する
     * @param time 設定する秒数
     */
    void SetCountdownTimer(float time) { m_countdownTimer = time; }

    // --- ランキングデータ取得用 ---

    /**
     * @brief 確定した最終順位の配列を取得する
     * @return const std::array<int, 4>& 1位〜4位のプレイヤーインデックス配列
     */
    const std::array<int, 4>& GetFinalRanking() const { return m_finalRanking; }

    /**
     * @brief 確定した最終タイムの配列を取得する
     * @return const std::array<float, 4>& 1位〜4位のタイム配列
     */
    const std::array<float, 4>& GetFinalTimes() const { return m_finalTimes; }

    /**
     * @brief 指定したIDのプレイヤーのゴールタイムを取得する
     * @param id プレイヤーのネットワークID
     * @return float ゴールタイム（未ゴールなら 0.0f）
     */
    float GetPlayerFinishTime(uint8_t id) const {
        auto it = m_finishTimes.find(id);
        return (it != m_finishTimes.end()) ? it->second : 0.0f;
    }
};