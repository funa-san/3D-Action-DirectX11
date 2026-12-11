/**
 * @file BotCourseLine.h
 * @brief ゲームの中で走る bot のためのコース（中心線・ゴールの位置・スタート位置の写し）
 * @details
 * bot はシーンをまたいで生きる（ロビー → レース → ロビー）ので、GameScene の StageManager を指さず、値だけを写して持つ
 * （写すのは LocalBotManager::SetCourse。このクラスは StageManager を知らないので、描画なしのテストでも使える）。
 * 進行度の物差しは StageManager / RaceManager と同じ（ゴールの点から、中心線の点の番号で数える）
 */
#pragma once
#include <DirectXMath.h>

#include <array>
#include <utility>
#include <vector>

#include "RaceRules.h"

/// @brief スタート位置と向き
struct BotStartPose
{
    DirectX::XMFLOAT3 pos = { 0.0f, 0.0f, 0.0f };
    float rotYDeg = 0.0f; ///< 向き（度。CarPhysicsState::yawDeg と同じ）
};

class BotCourseLine
{
public:
    static constexpr int GRID_COUNT = 4; ///< スタート位置の数（StageManager と同じ）

    BotCourseLine() = default;

    /**
     * @param points 中心線（1周分。StageManager::GetCenterPoint の 0〜点の数-1）
     * @param goalIndex ゴールラインの点
     * @param starts スタート位置（StageManager::GetStartPosition の 0〜3）
     */
    BotCourseLine(std::vector<DirectX::XMFLOAT3> points, int goalIndex, const std::array<BotStartPose, MAX_RACE_PLAYERS>& starts);

    /// @brief 走れるだけの中心線があるか
    bool IsValid() const { return m_points.size() >= 2; }

    /// @brief 中心線の点の数（1周）
    int GetPointCount() const { return static_cast<int>(m_points.size()); }

    /**
     * @brief スタート位置
     * @param gridIndex 0〜3（範囲外は端に寄せる）
     */
    const BotStartPose& GetStartPose(int gridIndex) const;

    /**
     * @brief 一番近い中心線の点
     * @param x, z 位置
     * @param hint 前回の点（負なら全部を探す）
     * @param range hint の前後何点まで探すか
     */
    int FindClosestIndex(float x, float z, int hint, int range) const;

    /**
     * @brief ゴールの点から、どれだけ進んだか（点の番号の単位。0 以上 点の数 未満）
     * @details StageManager::GetRaceProgress と同じく、近い区間へ垂線を下ろして求める
     */
    float GetIndexFromGoal(float x, float z, int hint, int range) const;

    /**
     * @brief ゴールの点から、中心線に沿って何だけ進んだか（道のりの距離。0 以上 1周の長さ 未満）
     * @details 先読みで「どれだけ先へ進めたか」を距離で比べるのに使う（点の番号だと、点の間隔で重みが変わる）
     */
    float GetDistanceFromGoal(float x, float z, int hint, int range) const;

    /// @brief 1周の道のり
    float GetLapLength() const { return m_lapLength; }

    /**
     * @brief 中心線から左へのずれ（左が正）
     * @details 大きさは、近くの区間までの距離（StageManager::IsOnRoad と同じ物差し。道の半分の幅＋縁石 = 2150 を超えるとダート）
     * @param x, z 位置
     * @param index 近くの点（FindClosestIndex の結果）
     */
    float GetLateralOffset(float x, float z, int index) const;

    /**
     * @brief 中心線を index から distance だけ進んだ所を、左へ lateral ずらした位置
     */
    DirectX::XMFLOAT2 FindPointAhead(int index, float distance, float lateral) const;

    /**
     * @brief 中心線を index から distance だけ進んだ所の、進む向き（長さ 1）
     */
    DirectX::XMFLOAT2 FindDirectionAhead(int index, float distance) const;

private:
    std::vector<DirectX::XMFLOAT3> m_points;          ///< 中心線（1周分）
    int m_goalIndex = 0;                              ///< ゴールラインの点
    std::array<BotStartPose, GRID_COUNT> m_starts{};  ///< スタート位置
    std::vector<float> m_pointDistances;              ///< 点 0 から各点までの道のり（最後の要素は1周の長さ）
    float m_lapLength = 0.0f;                         ///< 1周の道のり

    const DirectX::XMFLOAT3& PointAt(int index) const;    ///< 範囲外の番号は1周回して読む
    DirectX::XMFLOAT2 DirectionAt(int index) const;       ///< index から次の点への向き（長さ 1）

    /**
     * @brief 中心線を index から distance だけ進んだ所
     * @param index 進み始める点の番号
     * @param distance 進む道のり
     * @param outSegment その位置がある区間の始まりの点
     * @param outT 区間の中の割合（0〜1）
     */
    void WalkAhead(int index, float distance, int& outSegment, float& outT) const;
};
