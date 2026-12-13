/**
 * @file RemoteCarSounds.h
 * @brief 他車の走行音（アクセル音・ドリフト音）を、車ごとに距離と左右で鳴らす
 * @details
 * 音のために何も送らない。もう届いている他車の操作（アクセル・サイドブレーキ・ハンドル）と位置・速さから、
 * 自車と同じ条件（CarSoundMix）で鳴らす。聞こえ方は、自車の位置と向きから見た距離と左右で決める。
 * 音は今ある自車の音を仮に使う（あとで差し替える）。
 *
 * 回線の遅れをどう扱うかを、2つから選べる（違いを見せるため）
 * - 同期あり：画面に描いている位置（先読みして「今」に合わせた位置）から鳴らす。
 *             操作が変わったのが届いたら、届くまでに遅れた分だけ音を先に進める（画面の車も、遅れの分だけ先へ進めて描いている）
 * - 同期なし：届いたままの位置（遅れの分だけ後ろ。ゴーストの位置）から鳴らし、届いた瞬間から音を変え始める
 */
#pragma once
#include "Engine/Audio/ISoundPlayer.h"
#include "Game/RemoteCar/RemoteCarManager.h"

#include <cstdint>
#include <unordered_map>

class RemoteCarSounds
{
public:
    static constexpr float REMOTE_GAIN = 0.8f; ///< 他車の音を、自車より少し小さくする（自分の車の音が埋もれないように）

    /// @brief 回線の遅れの扱い
    enum class SyncMode
    {
        Synced, ///< 同期あり（画面の車と同じ時刻で鳴らす）
        Raw,    ///< 同期なし（届いたままの状態で鳴らす）
    };

    /// @brief 画面に出す名前
    static const char* ToName(SyncMode mode) { return (mode == SyncMode::Synced) ? "同期あり" : "同期なし"; }

    /// @brief 聞いている車（自車）の位置と向き
    struct Listener
    {
        float posX = 0.0f;
        float posZ = 0.0f;
        float yawDeg = 0.0f;
    };

    explicit RemoteCarSounds(ISoundPlayer& sound) : m_sound(sound) {}
    ~RemoteCarSounds() { Clear(); }

    RemoteCarSounds(const RemoteCarSounds&) = delete;
    RemoteCarSounds& operator=(const RemoteCarSounds&) = delete;

    /**
     * @brief 他車の音を、今の操作と位置に合わせる（他車を描く姿勢が決まった後に、毎フレーム呼ぶ）
     * @param cars 他車の一覧（いなくなった車の音はここで消す）
     * @param listener 聞いている車
     * @param dt フレームの経過時間
     */
    void Update(const RemoteCarManager::CarMap& cars, const Listener& listener, float dt);

    /// @brief 全部の音を消す
    void Clear();

    /// @brief 他車の音を鳴らすか（切ると、全部を消していく）
    void SetEnabled(bool isEnabled) { m_isEnabled = isEnabled; }
    bool IsEnabled() const { return m_isEnabled; }

    /// @brief 回線の遅れの扱い
    void SetSyncMode(SyncMode mode) { m_syncMode = mode; }
    SyncMode GetSyncMode() const { return m_syncMode; }

    /// @brief デバッグ画面（鳴らすか・同期あり／なし）
    void DrawDebugGUI();

private:
    /// @brief 先に進める時間の上限（先読みの上限と同じ。それより遅れて届いた分は、画面の車も進めていない）
    static constexpr float MAX_CATCH_UP_SEC = RemotePrediction::MAX_PREDICT_SEC;

    /// @brief 他車1台の音
    struct CarVoice
    {
        SoundEmitterId accel = 0;     ///< アクセル音
        SoundEmitterId curve = 0;     ///< ドリフト音
        float accelVolume = 0.0f;     ///< アクセル音の音量（距離をかける前、0〜1）
        float curveVolume = 0.0f;     ///< ドリフト音の音量（距離をかける前、0〜1）
        bool hasInput = false;        ///< 前のフレームの操作を覚えているか
        bool wasAccelInput = false;   ///< 前のフレームに、アクセルを踏んでいたか
        bool wasDriftInput = false;   ///< 前のフレームに、サイドブレーキを引いてハンドルを切っていたか
    };

    ISoundPlayer& m_sound;
    std::unordered_map<uint8_t, CarVoice> m_voices; ///< 持ち主のIDごとの音
    bool m_isEnabled = true;
    SyncMode m_syncMode = SyncMode::Synced;

    void Destroy(CarVoice& voice);
};
