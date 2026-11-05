/**
 * @file BotCourse.h
 * @brief bot が走る道（進行度から位置を決める）
 * @details
 * サーバーはコースの形を知らず、確かめるのは「進む速さ」と「進行度」だけ。
 * なので bot は本物のコースを読まず、1周が同じ長さの円を走る（ゲームの描画やファイルに依存しない）。
 * 進行度から位置を一意に決めるので、ゴール（進行度 3.0）とスタート（0.0）は同じ場所になり、次のレースで位置が飛ばない
 */
#pragma once
#include <cmath>
#include <numbers>

struct BotPose
{
    float x = 0.0f;
    float z = 0.0f;
    float headingRad = 0.0f; ///< 進む向き（Y軸まわり）
};

class BotCourse
{
public:
    /**
     * @param lapLength 1周の長さ
     * @param laneOffset 中心の円から外側へのずれ（bot ごとに変えて、同じ場所に重ならないようにする）
     */
    BotCourse(float lapLength, float laneOffset)
        : m_radius(lapLength / (2.0f * std::numbers::pi_v<float>) + laneOffset) {
    }

    /// @brief 進行度（周回数単位）の位置
    BotPose PoseAt(float progress) const
    {
        const float angle = 2.0f * std::numbers::pi_v<float> * progress;
        BotPose pose;
        pose.x = m_radius * std::cos(angle);
        pose.z = m_radius * std::sin(angle);
        pose.headingRad = angle + std::numbers::pi_v<float> * 0.5f; // 円の接線の向き
        return pose;
    }

private:
    float m_radius;
};
