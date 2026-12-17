#pragma once
#include <DirectXMath.h>
#include <cmath>

#include "Engine/Utility/TransformData.h"

namespace MathUtility
{
    float GetDistanceToSegmentXZ(DirectX::XMFLOAT3 p, DirectX::XMFLOAT3 a, DirectX::XMFLOAT3 b);

    /**
     * @brief 「60FPS時に毎フレーム factor だけ目標へ寄せる」補間を、
     *        フレームレート非依存の補間係数へ変換する
     * @param factor 60FPS時の1フレームあたりの補間係数（0〜1）
     * @param dt     デルタタイム（秒）
     * @return 今フレームで使うべき補間係数
     */
    float FrameRateIndependentLerp(float factor, float dt);

    /**
     * @brief 2つの角度(度)の最短差分を -180〜+180 の範囲で返す
     * @param from 現在の角度（度）
     * @param to   目標の角度（度）
     * @return -180〜+180 に畳んだ差分（度）
     */
    float ShortestAngleDeltaDeg(float from, float to);

    /**
     * @brief 角度(度)を 0〜360 の範囲へ折り返す
     * @details
     * if文1回だけの折り返しだと、1フレームで360度以上回った場合に
     * 範囲外へ抜けてしまうため fmod を使う
     */
    float WrapDegrees(float degrees);

    /**
     * @brief 2つの姿勢を線形補間する
     * @details 物理側の角度は折り返さない連続した値なので、そのまま補間できる
     * @param from t=0 の姿勢
     * @param to   t=1 の姿勢
     * @param t    補間の割合（0〜1）
     * @return 補間した姿勢
     */
    TransformData LerpTransform(const TransformData& from, const TransformData& to, float t);
}