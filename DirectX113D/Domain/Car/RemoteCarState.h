/**
 * @file RemoteCarState.h
 * @brief 届いた他車の状態
 */
#pragma once
#include <cstdint>
#include "Domain/Car/RemotePrediction.h"

struct RemoteCarState
{
    uint8_t clientId = 0;          ///< 持ち主のID
    RemoteMotion motion;           ///< 位置・速度（秒速）・向き・操作・道路上か（変化の速さは受け手が求める）
    float rotX = 0.0f;             ///< 車体の傾きX
    float rotZ = 0.0f;             ///< 車体の傾きZ
    float raceProgress = 0.0f;     ///< スタートからの進行度
    bool isFinished = false;       ///< 完走したか

    uint32_t receivedLocalMs = 0;  ///< 受け取ったローカル時刻
    uint32_t stateServerMs = 0;    ///< この状態を計算した時刻（サーバー時計）
    uint32_t receivedServerMs = 0; ///< 受け取った時刻（サーバー時計）
    uint32_t ageMs = 0;            ///< 計算されてから受け取るまでの時間（時計が合っていない・信用できない時は 0）
    bool isClockSynced = false;    ///< 時計が合っていて、上の2つの時刻を比べてよいか
};
/**
 * @brief 相手1人ぶんの回線の様子（受け手が測った値。ゲームの画面に出す）
 * @details 遅れは「相手が状態を計算してから、自分の画面に反映するまで」の時間（相手→サーバー→自分）。
 * 往復の時間（Ping）とは違い、相手の回線と自分の回線の両方の片道が入る。
 * ロスは連番の抜けから数える（届かなかったものと、遅れすぎて捨てたもの）
 */
struct PeerLinkStats
{
    float delayMs = 0.0f;      ///< 遅れ（なめらかにした値）
    bool hasDelay = false;     ///< 時計が合っていて、遅れを測れたか
    float lossPercent = 0.0f;  ///< 最近のパケットのうち、届かなかった割合（%）
};
