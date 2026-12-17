/**
 * @file RemoteCarSounds.h
 * @brief 他車の走行音（アクセル音・ドリフト音）を、車ごとに距離と左右で鳴らす
 * @details
 * 音のために何も送らない。もう届いている他車の操作（アクセル・サイドブレーキ・ハンドル）と位置・速さから、
 * 自車と同じ条件（CarSoundMix）で鳴らす。聞こえ方は、自車の位置と向きから見た距離と左右で決める。
 * 音は今ある自車の音を仮に使う（あとで差し替える）。
 *
 * 回線の遅れをどう扱うかを、3つから選べる（違いを耳で聞き比べるため）
 * - 同期あり：画面に描いている位置（先読みして「今」に合わせた位置）から鳴らす。
 *             操作が変わったのが届いたら、届くまでに遅れた分だけ音を先に進める（画面の車も、遅れの分だけ先へ進めて描いている）
 * - 同期なし：届いたままの位置（遅れの分だけ後ろ。ゴーストの位置）から鳴らし、届いた瞬間から音を変え始める
 * - 本当の音：bot だけ。通信を通らない本当の操作と位置で鳴らす（遅れが 0 の時の、正解の音）
 *
 * どれを鳴らしていても、3つの音量は毎フレーム全部求める。bot は本当の音と比べて、
 * 同期あり・同期なしの音が何 ms 遅れて鳴ったかを SoundLagMeter で測る
 */
#pragma once
#include "Engine/Audio/ISoundPlayer.h"
#include "Game/RemoteCar/RemoteCarManager.h"
#include "Game/RemoteCar/SoundLagMeter.h"
#include "Domain/Car/CarInputState.h"

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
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
        Truth,  ///< 本当の音（bot だけ。人の相手は同期ありで鳴らす）
    };

    /// @brief 画面に出す名前
    static const char* ToName(SyncMode mode);

    /// @brief 聞いている車（自車）の位置と向き
    struct Listener
    {
        float posX = 0.0f;
        float posZ = 0.0f;
        float yawDeg = 0.0f;
    };

    /// @brief 通信を通らない、本当の操作と走り（同じ PC で動く bot だけが分かる）
    struct TrueDrive
    {
        CarInputState input;
        float forwardSpeed = 0.0f; ///< 車体の向きに沿った速さ（1フレームあたり）
        float posX = 0.0f;
        float posZ = 0.0f;
        bool isRacing = false;     ///< 走っているか（GO の前とゴールした後は音を消していく）
    };

    /// @brief 車の ID から本当の操作を返す関数（分からない車は nullopt）
    using TruthSource = std::function<std::optional<TrueDrive>(uint8_t carId)>;

    explicit RemoteCarSounds(ISoundPlayer& sound) : m_sound(sound) {}
    ~RemoteCarSounds() { Clear(); }

    RemoteCarSounds(const RemoteCarSounds&) = delete;
    RemoteCarSounds& operator=(const RemoteCarSounds&) = delete;

    /**
     * @brief 他車の音を、今の操作と位置に合わせる（他車を描く姿勢が決まった後に、毎フレーム呼ぶ）
     * @param cars 他車の一覧（いなくなった車の音はここで消す）
     * @param listener 聞いている車
     * @param dt フレームの経過時間
     * @param nowMs このフレームの時刻（ずれを測るのに使う）
     * @param displayMs 他車を描いている時刻（RemoteCarManager::GetDisplayMs。自車と同じく「今 − 1ステップ」）。
     *                  同期ありの音はこの時刻に合わせる（「今」に合わせると、画面の車より1ステップ早く鳴る）
     * @param truth 本当の操作を返す関数（bot がいなければ空でよい）
     */
    void Update(const RemoteCarManager::CarMap& cars, const Listener& listener, float dt,
        uint32_t nowMs, uint32_t displayMs, const TruthSource& truth = {});

    /// @brief 全部の音を消す
    void Clear();

    /// @brief 他車の音を鳴らすか（切ると、全部を消していく）
    void SetEnabled(bool isEnabled) { m_isEnabled = isEnabled; }
    bool IsEnabled() const { return m_isEnabled; }

    /// @brief 回線の遅れの扱い
    void SetSyncMode(SyncMode mode) { m_syncMode = mode; }
    SyncMode GetSyncMode() const { return m_syncMode; }

    /**
     * @brief 1台の音だけを、距離も左右も関係なく同じ大きさで鳴らす（音の同期の確認）
     * @param carId 聞く車（nullopt なら、いつもどおり全部の車を距離と左右で鳴らす）
     */
    void SetSoloCar(std::optional<uint8_t> carId);

    /// @brief 1つの鳴らし方の、今の音量（距離をかける前、0〜1）
    struct Volumes
    {
        float accel = 0.0f;
        float curve = 0.0f;
    };

    /// @brief その車の今の音量（その車の音がまだ無ければ、全部 0）
    Volumes GetVolumes(uint8_t carId, SyncMode mode) const;

    /// @brief 本当の音が分かる車（bot）が、前のフレームにいたか
    bool HasTruth() const { return m_hasTruth; }

    /// @brief 同期あり・同期なしの音が、本当の音から何 ms 遅れて鳴ったか（直近）
    SoundLagMeter::Stats GetLagStats(SoundLagMeter::Track track) const { return m_lagMeter.GetStats(track, m_lastNowMs); }

    /// @brief 音のずれを ImGui の文字で出す（デバッグ画面と、画面の右上の両方で使う）
    void DrawLagStats() const;

    /// @brief デバッグ画面（鳴らすか・同期あり／なし／本当の音・ずれ）
    void DrawDebugGUI();

private:
    /// @brief 先に進める時間の上限（先読みの上限と同じ。それより遅れて届いた分は、画面の車も進めていない）
    static constexpr float MAX_CATCH_UP_SEC = RemotePrediction::MAX_PREDICT_SEC;
    static constexpr size_t TRACK_COUNT = 3; ///< SyncMode の数（同期あり・同期なし・本当の音）

    /// @brief 鳴らす音量が上がる速さの上限（1秒あたり）。0 から最大まで 25ms。
    /// 同期ありで先に進めて音量が跳ねても、ブツッと鳴らないように鳴り始めだけなめらかにする。
    /// ふだんのフェードイン（アクセル 3、ドリフト 10）より速いので、跳ねた時にしか効かない
    static constexpr float ONSET_RISE_PER_SEC = 40.0f;

    /// @brief 1つの鳴らし方の音量（距離をかける前、0〜1）
    struct VolumeTrack
    {
        float accel = 0.0f;           ///< アクセル音（鳴らす音量）
        float curve = 0.0f;           ///< ドリフト音（鳴らす音量）
        float accelLevel = 0.0f;      ///< アクセル音の本来の音量（先に進めた分を含む。鳴らす音量はこれを追う）
        float curveLevel = 0.0f;      ///< ドリフト音の本来の音量
        bool hasInput = false;        ///< 前のフレームの操作を覚えているか
        bool wasAccelInput = false;   ///< 前のフレームに、アクセルを踏んでいたか
        bool wasDriftInput = false;   ///< 前のフレームに、サイドブレーキを引いてハンドルを切っていたか
    };

    /// @brief 他車1台の音
    struct CarVoice
    {
        SoundEmitterId accel = 0; ///< アクセル音
        SoundEmitterId curve = 0; ///< ドリフト音
        std::array<VolumeTrack, TRACK_COUNT> tracks; ///< SyncMode の順
    };

    ISoundPlayer& m_sound;
    std::unordered_map<uint8_t, CarVoice> m_voices; ///< 持ち主のIDごとの音
    bool m_isEnabled = true;
    SyncMode m_syncMode = SyncMode::Synced;
    std::optional<uint8_t> m_soloCar; ///< この車の音だけを鳴らす（音の同期の確認）

    SoundLagMeter m_lagMeter;  ///< 本当の音からのずれ
    uint32_t m_lastNowMs = 0;  ///< 最後に Update した時刻（ずれの平均を取る期間に使う）
    bool m_hasTruth = false;   ///< 前のフレームに、本当の音が分かる車がいたか

    /**
     * @brief 1つの鳴らし方の音量を、1フレームぶん進める
     * @param track 進める音量
     * @param isDriving 走っているか（false なら消していく）
     * @param input その鳴らし方で使う操作
     * @param forwardSpeed その鳴らし方で使う速さ
     * @param dt フレームの経過時間
     * @param lateSec 操作が変わった時に、先に進める時間（同期ありだけ。ほかは 0）
     */
    static void Advance(VolumeTrack& track, bool isDriving, const CarInputState& input, float forwardSpeed, float dt, float lateSec);

    void Destroy(CarVoice& voice);
};
