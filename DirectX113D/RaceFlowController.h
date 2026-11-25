/**
 * @file RaceFlowController.h
 * @brief レースの進行（導入→カウントダウン→レース→リザルト）を制御する
 * @details ルール判定は RaceManager、演出・入力・シーン遷移はこのクラスが担当する
 */
#pragma once
#include "RaceManager.h"
#include "MenuCursorInput.h"

#include <d3d11.h>
#include <cstdint>
#include <memory>
#include <optional>

class CarController;
class CameraComponent;
class IRaceNetwork;
class IConnectionStatus;
class ISoundPlayer;
class IInputDevice;
struct TransformData;

class RaceFlowController
{
public:
    /**
     * @brief 進行に必要な参照を登録する
     * @details CarController と CameraComponent の生成後に呼ぶ
     * @param network GOの時刻・ゴールの報告に使う、レース中の通信の窓口
     * @param connection 回線が切れたかを調べる、接続の様子の窓口
     * @param sound カウントダウン・GO・ゴール・選択の音を鳴らす窓口
     * @param input リザルトの選択とリプレイの操作を読む窓口
     */
    void Init(RaceManager* raceManager,
        CarController* carController,
        CameraComponent* cameraComp,
        const TransformData* allOffset,
        IRaceNetwork* network,
        const IConnectionStatus* connection,
        ISoundPlayer* sound,
        const IInputDevice* input,
        ID3D11Device* device);

    /// @brief 現在の状態に応じて進行を更新する
    void Update(float dt);

    /// @brief 自分の通信が切れているか（UI用）
    bool IsConnectionLost() const;

    /// @brief GOAL演出の残り時間（UI用）
    float GetGoalAnimTimer() const { return m_localGoalTimer; }

    /// @brief リザルトの選択位置（UI用）
    int GetResultCursorIndex() const { return m_resultCursorIndex; }

    /**
     * @brief 結果の画面でリプレイを頼まれたか（1回読むと消える）
     * @details 記録はシーンが持っているので、シーンの切り替えはシーンが行う
     * @return 頼まれていれば true
     */
    bool ConsumeReplayRequest();

    /// @brief 結果の画面で、リプレイを頼める状態か（案内の表示用）
    bool CanRequestReplay() const;

    /**
     * @brief GOのローカル時刻（物理のステップの刻みを GO にそろえるのに使う）
     * @return まだ決まっていなければ nullopt
     */
    std::optional<uint32_t> GetGoLocalTime() const
    {
        return m_hasGoTime ? std::optional<uint32_t>(m_goLocalMs) : std::nullopt;
    }

private:
    static constexpr float COUNTDOWN_SEC = 3.0f;             ///< 3,2,1 の長さ
    static constexpr float GO_DISPLAY_SEC = 1.0f;            ///< GO!! の表示時間
    static constexpr uint32_t OFFLINE_START_DELAY_MS = 6000; ///< ソロ時のGOまで（導入3秒 + 3,2,1 の3秒）
    static constexpr int RESULT_ITEM_COUNT = 3;              ///< リザルトの選択肢の数（0:タイトル 1:ロビー 2:再戦）

    RaceManager* m_pRaceManager = nullptr;
    CarController* m_carController = nullptr; ///< 自車を動かす部品（持ち主は自車の GameObject）
    CameraComponent* m_cameraComp = nullptr; ///< カメラ（持ち主はカメラの GameObject）
    const TransformData* m_pAllOffset = nullptr;
    IRaceNetwork* m_network = nullptr; ///< レース中の通信の窓口（持ち主は Application）
    const IConnectionStatus* m_connection = nullptr; ///< 接続の様子（持ち主は Application）
    ISoundPlayer* m_sound = nullptr;   ///< 音の窓口（持ち主は Application）
    const IInputDevice* m_input = nullptr; ///< 入力の窓口（持ち主は Application）
    ID3D11Device* m_pDevice = nullptr;

    bool     m_isFirstFrame = true;       ///< 導入演出を1回だけ行う
    bool     m_hasGoTime = false;         ///< GOの時刻が決まったか
    uint32_t m_goLocalMs = 0;             ///< GOのローカル時刻
    float    m_localGoalTimer = -1.0f;    ///< GOAL演出の残り時間
    int      m_resultCursorIndex = 0;     ///< 0:タイトル 1:ロビー 2:再戦
    MenuCursorInput m_cursorInput;        ///< リザルトの上下の選択（スティックは倒しっぱなしで1回だけ）
    bool     m_isReplayRequested = false; ///< 結果の画面でリプレイを頼まれたか

    /// @brief 導入→3,2,1→GO!! を、GOの時刻を基準に進める
    void ProcessStartSequence();

    /// @brief 導入のカメラ演出を1回だけ始める
    void PlayIntroCameraOnce();

    /// @brief 自車の運転を AI に任せる（ゴールした時・結果が出ても未完走の時）
    void StartAutoDrive();

    /**
     * @brief GOの時刻を決める
     * @return 決まっていれば true（オンラインはサーバーの通知待ち）
     */
    bool TryResolveGoTime();

    /**
     * @brief GOまでの残り秒数から、今あるべき状態を返す
     * @param secondsUntilGo GOまでの秒数（過ぎていればマイナス）
     */
    static RaceState ToStartPhase(float secondsUntilGo);

    /**
     * @brief 開始シーケンスの状態を切り替え、音と操作を合わせる
     * @param current 切り替え前の状態
     * @param next 切り替え後の状態
     */
    void EnterStartPhase(RaceState current, RaceState next);

    /**
     * @brief リプレイのボタン（R / Y）が押されたら、レースの音を止めて頼まれたことを覚える
     * @return 押されたら true（そのフレームは他の入力を見ない）
     */
    bool CheckReplayRequest();

    void ProcessRankingState();                              ///< ランキングのスキップ入力
    void ProcessResultSelectState();                         ///< リザルトの選択とシーン遷移
    void ProcessRaceTransitionLogic(RaceState currentState); ///< 完走判定など
    void ProcessConnectionLostState();                       ///< 切断時の通知とタイトルへの復帰
    void StopRaceSounds();                                   ///< レース中の音を止める
};