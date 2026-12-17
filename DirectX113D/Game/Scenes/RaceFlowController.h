/**
 * @file RaceFlowController.h
 * @brief レースの進行（導入→カウントダウン→レース→リザルト）を制御する
 * @details ルール判定は RaceManager、演出・入力・シーン遷移はこのクラスが担当する。
 * 自車を操作し、シーンも切り替えるので、GameScene の一部として Scenes に置く。
 * Race のフォルダーには、車もシーンも知らないルールとインターフェースだけを残す（テストで偽物を渡せる形）
 */
#pragma once
#include "Game/Race/RaceManager.h"
#include "Engine/Input/MenuCursorInput.h"
#include "Game/Race/StartCountdown.h"
#include "Game/Race/StartCameraWork.h"

#include <d3d11.h>
#include <cstdint>
#include <memory>
#include <optional>

class CarController;
class Camera;
class IRaceNetwork;
class IConnectionStatus;
class ISoundPlayer;
class IInputDevice;
class IClock;
struct TransformData;

/**
 * @class RaceFlowController
 * @brief レースの進行役（導入 → カウントダウン → レース → ゴール演出 → リザルトの選択 → 次のシーン）
 * @details RaceManager の判定の結果を見て、自車の操作の可否・カメラ・音・シーンの切り替えを行う
 */
class RaceFlowController
{
public:
    /**
     * @brief 進行に必要な参照を登録する
     * @details CarController と Camera の生成後に呼ぶ
     * @param raceManager ルールの判定（持ち主は GameScene）
     * @param carController 自車を動かす部品（持ち主は自車の GameObject）
     * @param camera カメラ（持ち主はシーン）
     * @param allOffset 物理が動かす自車の姿勢（持ち主は GameScene）
     * @param network GOの時刻・ゴールの報告に使う、レース中の通信の窓口
     * @param connection 回線が切れたかを調べる、接続の様子の窓口
     * @param sound カウントダウン・GO・ゴール・選択の音を鳴らす窓口
     * @param input リザルトの選択とリプレイの操作を読む窓口
     * @param clock スタートの時刻を決めるのに使う時計
     * @param device 次のシーンへ切り替える時に渡すデバイス
     */
    void Init(RaceManager* raceManager,
        CarController* carController,
        Camera* camera,
        const TransformData* allOffset,
        IRaceNetwork* network,
        const IConnectionStatus* connection,
        ISoundPlayer* sound,
        const IInputDevice* input,
        const IClock* clock,
        ID3D11Device* device);

    /**
     * @brief 先頭に並ぶ車の位置を渡す（スタート前のカメラを、その車から自分の車まで流す。自分が先頭なら呼ばない）
     * @param pos 先頭のスタート位置
     */
    void SetLeadCarPosition(const DirectX::XMFLOAT3& pos) { m_leadCarPos = pos; }

    /// @brief スタートの演出の、画面を覆う黒の濃さ（1 で真っ黒、0 で何も覆わない。UI用）
    float GetStartFadeAlpha() const;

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
    std::optional<uint32_t> GetGoLocalTime() const { return m_countdown.GetGoLocalTime(); }

private:
    static constexpr int RESULT_ITEM_COUNT = 3;              ///< リザルトの選択肢の数（0:タイトル 1:ロビー 2:再戦）

    RaceManager* m_pRaceManager = nullptr; ///< ルールの判定（持ち主は GameScene）
    CarController* m_carController = nullptr; ///< 自車を動かす部品（持ち主は自車の GameObject）
    Camera* m_camera = nullptr; ///< カメラ（持ち主はシーン）
    const TransformData* m_pAllOffset = nullptr; ///< 物理が動かす自車の姿勢（持ち主は GameScene）
    IRaceNetwork* m_network = nullptr; ///< レース中の通信の窓口（持ち主は Application）
    const IConnectionStatus* m_connection = nullptr; ///< 接続の様子（持ち主は Application）
    ISoundPlayer* m_sound = nullptr;   ///< 音の窓口（持ち主は Application）
    const IInputDevice* m_input = nullptr; ///< 入力の窓口（持ち主は Application）
    ID3D11Device* m_pDevice = nullptr; ///< 次のシーンへ切り替える時に渡すデバイス

    const IClock* m_clock = nullptr;      ///< スタート前のカメラの進み具合を求める時計（持ち主は Application）
    bool     m_isStartCameraPlaying = true; ///< スタート前のカメラを動かしている間か（3,2,1 が始まるまで）
    float    m_startCameraSec = 0.0f;     ///< スタート前のカメラを始めてからの時間（明るくなる演出に使う）
    std::optional<DirectX::XMFLOAT3> m_leadCarPos; ///< 先頭に並ぶ車の位置（自分が先頭なら空）
    StartCountdown m_countdown;           ///< いつ GO か・今どの段階かを決める（時計と通信だけを知るのでテストできる）
    float    m_localGoalTimer = -1.0f;    ///< GOAL演出の残り時間
    int      m_resultCursorIndex = 0;     ///< 0:タイトル 1:ロビー 2:再戦
    MenuCursorInput m_cursorInput;        ///< リザルトの上下の選択（スティックは倒しっぱなしで1回だけ）
    bool     m_isReplayRequested = false; ///< 結果の画面でリプレイを頼まれたか

    /// @brief 導入→3,2,1→GO!! を、GOの時刻を基準に進める
    /// @param dt フレームの経過時間
    void ProcessStartSequence(float dt);

    /**
     * @brief スタート前のカメラを動かす（GO の時刻から逆算するので、処理落ちしても 3,2,1 と同時に終わる）
     * @param dt フレームの経過時間
     */
    void UpdateStartCamera(float dt);

    /// @brief スタート前のカメラを終え、車を追うカメラに戻す
    void EndStartCamera();

    /// @brief 自車の運転を AI に任せる（ゴールした時・結果が出ても未完走の時）
    void StartAutoDrive();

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