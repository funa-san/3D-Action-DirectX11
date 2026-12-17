/**
 * @file PredictionCompareView.h
 * @brief 先読みの見比べで、画面に出すもの（PredictionCompareDemo が作り、GameSceneUI が描く）
 */
#pragma once
#include "Domain/Car/RemotePrediction.h"

/// @brief 画面に出す見比べの様子
struct PredictionCompareView
{
    bool isVisible = false;                                        ///< 見比べ中か
    RemotePrediction::Mode mode = RemotePrediction::Mode::Physics; ///< 今の先読みの方式
    bool hasGap = false;                                           ///< ずれを測れた bot がいるか
    float gapCars = 0.0f;                                          ///< 直近のずれの平均（車の長さで何台分か）
};
