/**
 * @file CarInputState.h
 * @brief 車への操作（アクセル・ハンドル・サイドブレーキ・ダッシュ・スピン）
 * @details
 * 物理（CarPhysics）・先読み（RemotePrediction）・送信（通信の層）・入力の戦略（ゲームの層）が共有する型。
 * 受け手は届いた操作で同じ物理を回して他車を先読みするので、どの層からも同じ形で使えるようにここに置く
 */
#pragma once

struct CarInputState
{
    float accel = 0.0f;      ///< アクセル量（1.0で前進、-1.0で後退）
    float turn = 0.0f;       ///< ハンドル操作量（-1.0で右、1.0で左）
    bool handbrake = false;  ///< サイドブレーキのON/OFF
    bool boost = false;      ///< ダッシュ中か（アイテムを使った時。操作と同じように送り、受け手も同じ式で予想する）
    bool spin = false;       ///< オイルでスピン中か（ほかの操作は効かない。ダッシュと同じく送り、受け手も同じ式で回す）
};
