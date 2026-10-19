/**
 * @file ServerView.h
 * @brief サーバーが見ている自車（ゲームの型）
 * @details
 * 通信の層（ServerViewSync）がパケットをこの形に直して渡す。時刻はもうローカル時刻に直してあるので、
 * ゲーム側はサーバー時計もパケットも知らずに使える（RemoteCarState・ItemOutcome と同じ役目）
 */
#pragma once
#include "TransformData.h"

#include <cstdint>

struct ServerView
{
    TransformData pose;          ///< サーバーが最後に受け付けた自車の姿勢（大きさは入っていない）
    uint32_t stateLocalMs = 0;   ///< その状態を計算したローカル時刻（送った時の物理のステップの時刻に戻したもの）
    uint32_t uplinkMs = 0;       ///< 上り：計算してからサーバーが受け取るまで（時計合わせの誤差も含む）
    uint32_t arrivedLocalMs = 0; ///< この知らせを反映したローカル時刻
    bool isLastAccepted = true;  ///< 直近の自車の状態をサーバーが受け付けたか（false なら弾かれ、位置は最後に受け付けたまま）
};
