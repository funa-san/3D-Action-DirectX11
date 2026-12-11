/**
 * @file FakeRaceCourse.h
 * @brief テスト用の偽物のコースと、偽物の自車（IRaceCourse / IRaceCar）
 * @details
 * コースは 100 個の点が x 軸に並んだ輪で、ゴールラインは 0 番の点。位置の x がそのまま「点の番号」の物差しになる
 * （x = 99 → 1 へ進むとゴールラインを越える。x は 100 を超えても、一周した所として扱う）。
 * 車はバンパーの位置と時刻をテストが決める。RaceManager がこれらだけに依存するので、本物の代わりに渡せる
 */
#pragma once
#include "Game/Race/IRaceCourse.h"
#include "Game/Race/IRaceCar.h"

#include <cmath>

class FakeRaceCourse : public IRaceCourse
{
public:
    static constexpr int POINT_COUNT = 100;
    bool isOnRoad = true; ///< 道路の上か（テストが決める）

    int GetTotalPointsCount() const override { return POINT_COUNT; }
    int GetGoalLineIndex() const override { return 0; }

    DirectX::XMFLOAT3 GetCenterPoint(int index) const override
    {
        const int wrapped = ((index % POINT_COUNT) + POINT_COUNT) % POINT_COUNT;
        return { static_cast<float>(wrapped), 0.0f, 5.0f };
    }

    float FindProgress(const DirectX::XMFLOAT3& pos, int) const override
    {
        float progress = std::fmod(pos.x, static_cast<float>(POINT_COUNT));
        if (progress < 0.0f) progress += static_cast<float>(POINT_COUNT);
        return progress;
    }

    int FindClosestPoint(const DirectX::XMFLOAT3& pos, int hintIndex) const override
    {
        return static_cast<int>(std::floor(FindProgress(pos, hintIndex))) % POINT_COUNT;
    }

    bool CheckOnRoad(const DirectX::XMFLOAT3&) override { return isOnRoad; }
};

class FakeRaceCar : public IRaceCar
{
public:
    RaceData data;
    DirectX::XMFLOAT3 bumper = { 0.0f, 0.0f, 0.0f };    ///< 前のバンパー（テストが動かす）
    DirectX::XMFLOAT3 oldBumper = { 0.0f, 0.0f, 0.0f }; ///< 前回の判定の時のバンパー（RaceManager が書く）
    uint32_t physicsTimeMs = 0;                          ///< 今の位置を計算した時刻（テストが進める）
    uint8_t id = 1;
    bool lastOnRoad = true;                              ///< RaceManager が伝えた「道路の上か」

    // ---- IRaceVehicle ----
    float GetRaceProgress() const override { return data.GetTotalProgress(); }
    uint8_t GetId() const override { return id; }
    bool IsFinished() const override { return data.IsFinished(); }
    uint32_t GetFinishTimeMs() const override { return data.GetFinishTimeMs(); }

    // ---- IRaceCar ----
    RaceData& GetRaceData() override { return data; }
    const RaceData& GetRaceData() const override { return data; }
    DirectX::XMFLOAT3 GetPosition() const override { return bumper; }
    DirectX::XMFLOAT3 GetFrontBumperPos() const override { return bumper; }
    DirectX::XMFLOAT3 GetOldBumperPos() const override { return oldBumper; }
    void SetOldBumperPos(DirectX::XMFLOAT3 pos) override { oldBumper = pos; }
    void SetOldPos(DirectX::XMFLOAT3) override {}
    uint32_t GetPhysicsTimeMs() const override { return physicsTimeMs; }
    void SetIsOnRoad(bool isOnRoad) override { lastOnRoad = isOnRoad; }
};
