/**
 * @file RemoteCarState.h
 * @brief 届いた他車の状態
 */
#pragma once
#include <cstdint>
#include "RemotePrediction.h"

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