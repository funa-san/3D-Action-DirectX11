/**
 * @file CarInputState.h
 * @brief 車への操作（アクセル・ハンドル・サイドブレーキ・ダッシュ・スピン）
 * @details
 * 物理（CarPhysics）・先読み（RemotePrediction）・送信（通信の層）・入力の戦略（ゲームの層）が共有する型。
 * サーバーも同じ物理で届いた状態を確かめるので、本体は Shared/CarPhysicsCore.h にある。
 * クライアントの中では、これまでどおりこのファイルを include すればよい
 */
#pragma once
#include "CarPhysicsCore.h"
