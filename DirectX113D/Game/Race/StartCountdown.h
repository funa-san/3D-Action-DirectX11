/**
 * @file StartCountdown.h
 * @brief レースのスタート（導入 → 3,2,1 → GO!! → レース）の時刻を決める
 * @details
 * RaceFlowController から「いつ GO か・今どの段階か・3,2,1 の音を鳴らすか」を決める所だけを分けたもの。
 * 音・車・カメラ・シーンを知らず、通信（IRaceNetwork）と時計（IClock）だけに依存するので、
 * 偽物を渡せばゲームを起動せずにテストで動かせる。決めた結果に合わせて音や操作を変えるのは RaceFlowController
 */
#pragma once
#include "Game/Race/RaceManager.h"

#include <cstdint>
#include <optional>

class IRaceNetwork;
class IClock;

/// @brief 1フレーム分の、スタートの進み具合
struct StartCountdownStep
{
    bool hasGoTime = false;               ///< GO の時刻が決まっているか（オンラインはサーバーの知らせを待つ）
    std::optional<uint32_t> goResolvedMs; ///< このフレームで GO の時刻が決まった（1回だけ入る。レースタイムと操作の起点にする）
    RaceState phase = RaceState::WaitSync; ///< 今あるべき段階
    float timer = 0.0f;                   ///< UI のタイマー（Countdown で 2.99→0、Go で 0→-1）
    bool shouldBeep = false;              ///< 3,2,1 の秒が切り替わった（段階は Countdown のまま）
};

class StartCountdown
{
public:
    static constexpr float COUNTDOWN_SEC = 3.0f;             ///< 3,2,1 の長さ
    static constexpr float GO_DISPLAY_SEC = 1.0f;            ///< GO!! の表示時間
    static constexpr uint32_t OFFLINE_START_DELAY_MS = 6000; ///< ソロ時のGOまで（導入3秒 + 3,2,1 の3秒）

    /// @brief 使う通信と時計を受け取る（レースの始めに呼ぶ）
    void Init(const IRaceNetwork& network, const IClock& clock);

    /**
     * @brief 今の時刻から、スタートの進み具合を求める（スタートの段階の間、毎フレーム呼ぶ）
     * @param currentPhase 今の段階
     * @param currentTimer 今の UI のタイマー（3,2,1 の秒が切り替わったかを調べるのに使う）
     */
    StartCountdownStep Update(RaceState currentPhase, float currentTimer);

    /// @brief GO のローカル時刻（まだ決まっていなければ nullopt）
    std::optional<uint32_t> GetGoLocalTime() const;

    /**
     * @brief GO までの残り秒数から、今あるべき段階を返す
     * @param secondsUntilGo GO までの秒数（過ぎていればマイナス）
     */
    static RaceState ToStartPhase(float secondsUntilGo);

private:
    const IRaceNetwork* m_network = nullptr;
    const IClock* m_clock = nullptr;
    bool m_hasGoTime = false; ///< GO の時刻が決まったか
    uint32_t m_goLocalMs = 0; ///< GO のローカル時刻

    /// @brief GO の時刻を決める（オンラインはサーバーの知らせ、ソロは今から決まった時間後）
    /// @return このフレームで初めて決まったなら true
    bool TryResolveGoTime();
};
