/**
 * @file ISoundPlayer.h
 * @brief 効果音と BGM を鳴らす窓口（インターフェース）
 * @details
 * シーンや部品はこのインターフェースだけを知り、具体的な音のクラス（Sound / XAudio2）には直接依存しない（依存性逆転の原則）。
 * 何もしない偽物を渡せば、音の出ない環境やテストでもそのまま動かせる
 */
#pragma once
#include "Engine/Audio/SoundData.h"

class ISoundPlayer
{
public:
    virtual ~ISoundPlayer() = default;

    virtual void Play(SOUND_LABEL label) = 0;                   ///< 最初から鳴らす
    virtual void Stop(SOUND_LABEL label) = 0;                   ///< 止める
    virtual void Resume(SOUND_LABEL label) = 0;                 ///< 止めた所から再開する
    virtual bool IsPlaying(SOUND_LABEL label) const = 0;        ///< 今鳴っているか
    virtual void SetVolume(SOUND_LABEL label, float volume) = 0; ///< 音量を変える（鳴らしていない音には何もしない）
};
