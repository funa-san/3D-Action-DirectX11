/**
 * @file ISoundPlayer.h
 * @brief 効果音と BGM を鳴らす窓口（インターフェース）
 * @details
 * シーンや部品はこのインターフェースだけを知り、具体的な音のクラス（Sound / XAudio2）には直接依存しない（依存性逆転の原則）。
 * 何もしない偽物を渡せば、音の出ない環境やテストでもそのまま動かせる
 */
#pragma once
#include "Engine/Audio/SoundData.h"

#include <cstdint>

/// @brief 音源の番号（0 は「無い」。作れなかった時も 0 が返る）
using SoundEmitterId = uint32_t;

class ISoundPlayer
{
public:
    virtual ~ISoundPlayer() = default;

    virtual void Play(SOUND_LABEL label) = 0;                   ///< 最初から鳴らす
    virtual void Stop(SOUND_LABEL label) = 0;                   ///< 止める
    virtual void Resume(SOUND_LABEL label) = 0;                 ///< 止めた所から再開する
    virtual bool IsPlaying(SOUND_LABEL label) const = 0;        ///< 今鳴っているか
    virtual void SetVolume(SOUND_LABEL label, float volume) = 0; ///< 音量を変える（鳴らしていない音には何もしない）

    /// @brief BGM を鳴らすか（切ると BGM だけを無音にする。シーンが変わっても続く。効果音の聞き比べや録画のため）
    virtual void SetBgmEnabled(bool isEnabled) = 0;
    virtual bool IsBgmEnabled() const = 0; ///< BGM を鳴らしているか

    // ---- 音源（同じ音を、車ごとなど何か所でも同時に鳴らす） ----
    // 上の Play などは「1つの音につき1か所」なので、他車のように同じ音を何台分も鳴らす時はこちらを使う

    /**
     * @brief 音源を作り、音量 0 で鳴らし始める（ループの音はずっと鳴り続ける）
     * @return 音源の番号（鳴らせなければ 0）
     */
    virtual SoundEmitterId CreateEmitter(SOUND_LABEL label) = 0;

    /**
     * @brief 音源の大きさと左右を変える（0 や消した番号には何もしない）
     * @param volume 0〜1
     * @param pan -1 が左、+1 が右
     */
    virtual void SetEmitter(SoundEmitterId id, float volume, float pan) = 0;

    /// @brief 音源を止めて消す（0 や消した番号には何もしない）
    virtual void DestroyEmitter(SoundEmitterId id) = 0;
};
