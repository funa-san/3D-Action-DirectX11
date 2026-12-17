/**
 * @file SoundData.h
 * @brief サウンドのラベルやファイルパス、ループ設定などのパラメータ定義
 */
#pragma once
#include <windows.h>

 /**
  * @enum SoundLabel
  * @brief サウンドファイルの種類を識別するための列挙型
  */
enum class SoundLabel
{
    TitleBGM = 0,     ///< タイトル＆ロビー用BGM
    GameBGM,          ///< ゲーム本編用BGM
    DecisionSE,       ///< 決定時のSE
    ReadySE,          ///< 準備完了時のSE
    CancelSE,         ///< キャンセル時のSE
    RankingSE,        ///< ランキングのシュッというSE
    CursorSE,         ///< カーソル移動のSE
    CountdownSE,      ///< カウントダウン（3・2・1）のSE
    GoSE,             ///< スタート（GO!!）のSE
    GoalSE,           ///< ゴール時のSE
    AcceleratorSE,    ///< アクセル音
    CurveSE,          ///< カーブ（ドリフト）音

    Max,              ///< サウンドの最大数（終端管理用）
};

// 既存のコードとの互換性のためのエイリアス
using SOUND_LABEL = SoundLabel;
constexpr auto SOUND_LABEL_MAX = SoundLabel::Max;

/**
 * @struct SoundParam
 * @brief 個々のサウンドのロードパラメータを格納する構造体
 */
struct SoundParam
{
    LPCSTR filename;    ///< 音声ファイルまでのパス
    bool bLoop;         ///< trueでループ再生（BGMはtrue、SEはfalse）
    bool isBgm = false; ///< BGM か（BGM を切った時は、これだけを無音にする）
};

/**
 * @brief すべてのサウンドの設定を管理するテーブルデータ
 */
inline const SoundParam g_SoundParamList[static_cast<int>(SoundLabel::Max)] =
{
    { "Asset/Sound/BGM/TitleBGM.wav", true, true },
    { "Asset/Sound/BGM/GameBGM.wav", true, true },
    { "Asset/Sound/SE/DecisionSE.wav", false },
    { "Asset/Sound/SE/ReadySE.wav", false },
    { "Asset/Sound/SE/CancelSE.wav", false },
    { "Asset/Sound/SE/RankingSE.wav", false },
    { "Asset/Sound/SE/CursorSE.wav", false },
    { "Asset/Sound/SE/CountdownSE.wav", false },
    { "Asset/Sound/SE/GoSE.wav", false },
    { "Asset/Sound/SE/GoalSE.wav", false },
    { "Asset/Sound/SE/AcceleratorSE.wav", true },
    { "Asset/Sound/SE/CurveSE.wav", true },
};