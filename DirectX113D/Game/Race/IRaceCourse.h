/**
 * @file IRaceCourse.h
 * @brief レースの判定に使うコースの形（インターフェース）
 * @details
 * 周回・ゴール・順位の判定（RaceManager）は、コースの描画や読み込み（StageManager）を知らず、これだけを使う。
 * コースは中心線の点の並びで、進行度は「点の番号」の物差しで表す（ゴールラインの点を 0 とした周回の割合にする）。
 * テストでは、まっすぐな線のような単純な偽物のコースを渡せる
 */
#pragma once
#include <DirectXMath.h>

class IRaceCourse
{
public:
    virtual ~IRaceCourse() = default;

    virtual int GetTotalPointsCount() const = 0;          ///< 中心線の点の数（1周）
    virtual int GetGoalLineIndex() const = 0;             ///< ゴールラインがある点の番号
    virtual DirectX::XMFLOAT3 GetCenterPoint(int index) const = 0; ///< 中心線の点（番号は一周しても使える）

    /**
     * @brief その位置が、中心線のどこにいるか（点の番号の物差し。小数で点の間も表す）
     * @param pos 調べる位置（ワールド座標）
     * @param hintIndex 前に近かった点（ここの近くから探す）
     */
    virtual float FindProgress(const DirectX::XMFLOAT3& pos, int hintIndex) const = 0;

    /// @brief その位置にいちばん近い点の番号
    virtual int FindClosestPoint(const DirectX::XMFLOAT3& pos, int hintIndex) const = 0;

    /// @brief その位置が道路の上か（外れていれば、ダートで遅くなる）
    virtual bool CheckOnRoad(const DirectX::XMFLOAT3& pos) = 0;
};
