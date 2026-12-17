/**
 * @file SoundCheckPanel.h
 * @brief 音の同期の確認（bot 1台の音だけを聞きながら、本当の音・同期あり・同期なしの音量を並べて見る）
 * @details
 * F6 で始めると、選んでいる bot がその場で決まったリズムの音を出す（SoundCheckDriver）。
 * ほかの車の音と BGM を消し、その bot の音だけを距離に関係なく同じ大きさで鳴らすので、耳だけで比べやすい。
 *
 * 画面には、3つの鳴らし方の音量を同じ時間の軸で上下に並べて流す。本当の音が鳴り始めた瞬間に縦線を引くので、
 * 線より右から始まっていれば、その分だけ遅れて鳴っている
 */
#pragma once
#include "Game/RemoteCar/RemoteCarSounds.h"

#include <array>
#include <cstdint>
#include <deque>

class ISoundPlayer;
class LocalBotManager;

class SoundCheckPanel
{
public:
    /// @brief 始める・やめる（BGM は始めた時に消し、やめたら元に戻す）
    void SetEnabled(bool isEnabled, LocalBotManager& bots, RemoteCarSounds& sounds, ISoundPlayer& player);

    bool IsEnabled() const { return m_isEnabled; }

    /**
     * @brief 聞く車を選んでいる bot にする（RemoteCarSounds::Update の前に毎フレーム呼ぶ）
     */
    void SelectCar(const LocalBotManager& bots, RemoteCarSounds& sounds);

    /// @brief 今の音量を記録する（RemoteCarSounds::Update の後に毎フレーム呼ぶ）
    void Record(const RemoteCarSounds& sounds, uint32_t nowMs);

    /// @brief 画面を出す（閉じるが押されたら false を返す）
    bool Draw(LocalBotManager& bots, RemoteCarSounds& sounds);

private:
    static constexpr uint32_t HISTORY_MS = 6000; ///< グラフに出す長さ（リズム1回り 7秒 のほとんどが入る）
    static constexpr size_t MODE_COUNT = 3;      ///< RemoteCarSounds::SyncMode の数

    /// @brief 1フレームぶんの音量
    struct Sample
    {
        uint32_t timeMs = 0;
        std::array<RemoteCarSounds::Volumes, MODE_COUNT> volumes; ///< SyncMode の順
        bool isAccelStart = false; ///< 本当のアクセル音が、ここで鳴り始めた
        bool isCurveStart = false; ///< 本当のドリフト音が、ここで鳴り始めた
    };

    bool m_isEnabled = false;
    bool m_wasBgmEnabled = true;   ///< 始める前の BGM の設定
    std::optional<uint8_t> m_carId; ///< 聞いている車
    std::deque<Sample> m_samples;  ///< 直近の音量（古い順）

    /// @brief 3つの鳴らし方の音量を、上下に並べて描く
    void DrawTimeline(RemoteCarSounds::SyncMode playing) const;
};
