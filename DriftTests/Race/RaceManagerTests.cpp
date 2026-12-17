/**
 * @file RaceManagerTests.cpp
 * @brief 周回・ゴール・順位の判定のテスト（RaceManager に偽物のコースと車を渡す）
 * @details
 * コースは x がそのまま「点の番号」になる輪（FakeRaceCourse）。車を x 方向へ 2 ずつ、16ms ごとに進めて、
 * ゴールラインを越えた回数・ゴールタイムの補間・結果の画面への切り替えを確かめる
 */
#include <CppUnitTest.h>

#include "Support/FakeRaceCourse.h"
#include "Game/Race/RaceManager.h"
#include "Domain/Race/RaceResult.h"

#include <array>
#include <utility>
#include <vector>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace Microsoft::VisualStudio::CppUnitTestFramework
{
    template <> inline std::wstring ToString<RaceState>(const RaceState& state)
    {
        return std::to_wstring(static_cast<int>(state));
    }
}

namespace RaceManagerTests
{
    constexpr uint32_t T0 = 100'000;  ///< GO の時刻
    constexpr uint32_t STEP_MS = 16;  ///< 1回の判定で進む時間
    constexpr float STEP_X = 2.0f;    ///< 1回の判定で進む距離（点の番号の物差し）
    constexpr float START_X = 95.0f;  ///< スタート位置（ゴールラインの少し手前）

    /// @brief 偽物のコースと車で、RaceManager を動かす台
    struct RaceRig
    {
        FakeRaceCourse course;
        FakeRaceCar car;
        RaceManager race;
        uint32_t nowMs = T0;
        RaceJudgeInput input;

        explicit RaceRig(RaceManager::RaceSlotFinder findSlot = {})
        {
            car.bumper = { START_X, 0.0f, 0.0f };
            car.oldBumper = car.bumper;
            car.physicsTimeMs = nowMs;
            race.Init(&course, &car, std::move(findSlot));
        }

        /// @brief GO の時刻を決めて、レース中にする
        void StartRace()
        {
            race.SetRaceStartTime(T0);
            race.SetState(RaceState::Racing);
        }

        /// @brief バンパーを x まで動かして1回判定する
        void StepTo(float x, uint32_t stepMs = STEP_MS)
        {
            nowMs += stepMs;
            car.bumper.x = x;
            car.physicsTimeMs = nowMs;
            input.dt = static_cast<float>(stepMs) / 1000.0f;
            race.Update(input);
        }

        /// @brief 今の位置から x まで、2 ずつ進める
        void DriveTo(float x)
        {
            while (car.bumper.x + STEP_X <= x + 0.001f)
            {
                StepTo(car.bumper.x + STEP_X);
            }
        }
    };

    TEST_CLASS(FinishTests)
    {
    public:
        TEST_METHOD(FinishesOnTheFourthCrossingWithInterpolatedTime)
        {
            RaceRig rig;
            rig.StartRace();

            // 1回目の通過でスタート（1周目）、そのあと3周して、4回目の通過でゴール
            rig.DriveTo(399.0f);
            Assert::IsFalse(rig.car.data.IsFinished(), L"3周目の途中ではまだゴールしない");
            Assert::AreEqual(3, rig.car.data.GetCurrentLap());

            // 399 → 401：ラインまで 1、ラインから 1 なので、ちょうど真ん中（8ms 後）に越えた
            const uint32_t beforeMs = rig.nowMs;
            rig.StepTo(401.0f);

            Assert::IsTrue(rig.car.data.IsFinished(), L"4回目の通過でゴール");
            Assert::IsTrue(rig.race.ConsumeGoalEvent(), L"ゴールの知らせが出る");
            Assert::IsFalse(rig.race.ConsumeGoalEvent(), L"知らせは1回だけ");
            Assert::AreEqual(beforeMs + STEP_MS / 2 - T0, rig.race.GetLocalFinishTimeMs(),
                L"ゴールタイムは、ラインを越えた瞬間を前後の位置で補間した時刻（フレームの区切りではない）");
        }

        TEST_METHOD(NoFinishBeforeGo)
        {
            RaceRig rig;
            rig.race.SetState(RaceState::Racing); // GO の時刻を決めずに走らせる

            rig.DriveTo(401.0f);
            Assert::IsFalse(rig.car.data.IsFinished(), L"GO の時刻が決まる前はゴールにしない");
            Assert::IsFalse(rig.race.ConsumeGoalEvent());
        }

        TEST_METHOD(LapDoesNotCountWithoutPassingHalfway)
        {
            RaceRig rig;
            rig.StartRace();

            rig.DriveTo(103.0f); // ラインを越えて1周目
            Assert::AreEqual(1, rig.car.data.GetCurrentLap());

            // 半周を通らずに、ラインの手前へ戻ってからもう一度越える（ショートカットや行き来では周回を数えない）
            rig.StepTo(101.0f);
            rig.StepTo(99.0f);
            rig.StepTo(97.0f);
            rig.StepTo(99.0f);
            rig.StepTo(101.0f);
            rig.StepTo(103.0f);

            Assert::AreEqual(1, rig.car.data.GetCurrentLap(), L"半周を通っていなければ、周回は増えない");
        }

        TEST_METHOD(ProgressCountsLaps)
        {
            RaceRig rig;
            rig.StartRace();

            rig.DriveTo(151.0f);
            Assert::AreEqual(0.51f, rig.car.data.GetTotalProgress(), 0.001f, L"1回目の通過から半周 ＝ 0.51 周");
        }
    };

    TEST_CLASS(ResultTests)
    {
    public:
        TEST_METHOD(SoloShowsRankingAfterTheFinishDelay)
        {
            RaceRig rig;
            rig.StartRace();
            rig.DriveTo(401.0f);
            Assert::IsTrue(rig.car.data.IsFinished());

            rig.StepTo(401.0f, 500);
            Assert::AreEqual(RaceState::Finished, rig.race.GetState(), L"ゴールしたら、少しの間はゴールの演出");

            for (int i = 0; i < 6; ++i) rig.StepTo(401.0f, 500); // 3 秒待つ
            Assert::AreEqual(RaceState::Ranking, rig.race.GetState(), L"そのあと結果の画面");
            Assert::AreEqual(0, rig.race.GetFinalRanking()[0], L"ソロは自分が1位");
            Assert::AreEqual(static_cast<float>(rig.race.GetLocalFinishTimeMs()) / 1000.0f, rig.race.GetFinalTimes()[0]);
            Assert::AreEqual(-1, rig.race.GetFinalRanking()[1], L"2位以下はいない");
        }

        TEST_METHOD(OnlineUsesTheServerOrder)
        {
            // ID 1 は 1P、ID 2 は 2P
            RaceRig rig([](uint8_t clientId) { return clientId == 1 ? 0 : clientId == 2 ? 1 : -1; });
            rig.StartRace();

            RaceResult result;
            result.entries.push_back({ 2, 50'000u });     // 1位は 2P（50 秒）
            result.entries.push_back({ 1, std::nullopt }); // 2位は 1P（未完走）
            rig.input.isOnline = true;
            rig.input.serverResult = &result;

            rig.StepTo(START_X + STEP_X);

            Assert::AreEqual(RaceState::Ranking, rig.race.GetState(), L"サーバーの着順が届いたら、すぐ結果の画面");
            Assert::AreEqual(1, rig.race.GetFinalRanking()[0], L"1位は 2P");
            Assert::AreEqual(0, rig.race.GetFinalRanking()[1], L"2位は 1P");
            Assert::AreEqual(50.0f, rig.race.GetFinalTimes()[0]);
            Assert::AreEqual(-1.0f, rig.race.GetFinalTimes()[1], L"未完走はタイムなし");
        }
    };

    /// @brief 順位を比べるだけの偽物の車
    class FakeVehicle : public IRaceVehicle
    {
    public:
        FakeVehicle(uint8_t id, float progress, bool isFinished = false, uint32_t finishTimeMs = 0)
            : m_id(id), m_progress(progress), m_isFinished(isFinished), m_finishTimeMs(finishTimeMs) {}
        float GetRaceProgress() const override { return m_progress; }
        uint8_t GetId() const override { return m_id; }
        bool IsFinished() const override { return m_isFinished; }
        uint32_t GetFinishTimeMs() const override { return m_finishTimeMs; }
    private:
        uint8_t m_id;
        float m_progress;
        bool m_isFinished;
        uint32_t m_finishTimeMs;
    };

    TEST_CLASS(OnlineFinishTests)
    {
    public:
        // 再戦の時、前のレースの「ゴール済み」の座標が読み込み直後にまとめて届く。GO より前のゴールは数えない
        TEST_METHOD(FinishFromBeforeGoDoesNotEndTheRace)
        {
            RaceRig rig;
            rig.StartRace();

            const FakeVehicle staleBot(2, 3.0f, true, T0 - 5000);
            const std::array<const IRaceVehicle*, 1> others{ &staleBot };
            rig.input.isOnline = true;
            rig.input.otherCars = others;

            rig.StepTo(START_X + STEP_X);

            Assert::AreEqual(RaceState::Racing, rig.race.GetState(), L"前のレースのゴールでは、結果待ちにしない");
        }

        TEST_METHOD(FinishAfterGoWaitsForTheResult)
        {
            RaceRig rig;
            rig.StartRace();

            const FakeVehicle winner(2, 3.0f, true, T0 + 60'000);
            const std::array<const IRaceVehicle*, 1> others{ &winner };
            rig.input.isOnline = true;
            rig.input.otherCars = others;

            rig.StepTo(START_X + STEP_X);

            Assert::AreEqual(RaceState::Finished, rig.race.GetState(), L"このレースで誰かがゴールしたら、結果待ち");
        }
    };

    TEST_CLASS(RankAndCourseTests)
    {
    public:
        TEST_METHOD(RankFollowsProgress)
        {
            const FakeVehicle me(2, 1.5f);
            const FakeVehicle ahead(3, 1.8f);
            const FakeVehicle behind(4, 0.9f);
            const std::array<const IRaceVehicle*, 2> others = { &ahead, &behind };

            Assert::AreEqual(2, RaceManager::CalculateRank(me, others), L"前に1台いれば2位");
        }

        TEST_METHOD(TieGoesToTheSmallerId)
        {
            const FakeVehicle me(2, 1.5f);
            const FakeVehicle sameSmaller(1, 1.5f);
            const FakeVehicle sameLarger(3, 1.5f);

            const std::array<const IRaceVehicle*, 1> smaller = { &sameSmaller };
            const std::array<const IRaceVehicle*, 1> larger = { &sameLarger };
            Assert::AreEqual(2, RaceManager::CalculateRank(me, smaller), L"同じ進行度なら ID の小さい方が前");
            Assert::AreEqual(1, RaceManager::CalculateRank(me, larger));
        }

        TEST_METHOD(FinishedCarStaysAheadAfterTheGoal)
        {
            // ゴールした車は、その後ゆっくり走って進行度で抜かれても前のまま
            const FakeVehicle me(2, 3.4f);
            const FakeVehicle finishedSlow(3, 3.05f, true, 1000);
            const std::array<const IRaceVehicle*, 1> others = { &finishedSlow };
            Assert::AreEqual(2, RaceManager::CalculateRank(me, others), L"ゴールしていない車は、ゴールした車より後ろ");

            // ゴールした車どうしは、ゴールした時刻の早い方が前（進行度は見ない）
            const FakeVehicle meFinished(2, 3.01f, true, 1200);
            const FakeVehicle laterButFurther(4, 3.9f, true, 1500);
            const std::array<const IRaceVehicle*, 2> finishedOthers = { &finishedSlow, &laterButFurther };
            Assert::AreEqual(2, RaceManager::CalculateRank(meFinished, finishedOthers), L"1000ms の人の次、1500ms の人の前");
        }

        TEST_METHOD(FinishOrderSurvivesClockWrap)
        {
            // 時計が32bitで一周する直前と直後にゴールしても、先にゴールした方が前
            const FakeVehicle me(2, 3.0f, true, 5);
            const FakeVehicle beforeWrap(3, 3.0f, true, 0xFFFFFFF0u);
            const std::array<const IRaceVehicle*, 1> others = { &beforeWrap };
            Assert::AreEqual(2, RaceManager::CalculateRank(me, others));
        }

        TEST_METHOD(AutoDriveAimsAheadOnTheCourse)
        {
            RaceRig rig;
            rig.StepTo(START_X + 4.0f); // 99 の点にいる

            const DirectX::XMFLOAT2 target = rig.race.GetAutoDriveTarget();
            Assert::AreEqual(7.0f, target.x, L"今いる点（99）の 8 個先（一周して 7）のコースの中心を目指す");
            Assert::AreEqual(5.0f, target.y);
        }

        TEST_METHOD(TellsTheCarWhenOffRoad)
        {
            RaceRig rig;
            rig.course.isOnRoad = false;
            rig.StepTo(START_X + STEP_X);

            Assert::IsFalse(rig.car.lastOnRoad, L"道路から外れたことを車に伝える（ダートで遅くなる）");
            Assert::IsFalse(rig.race.GetIsOnRoad());
        }
    };
}
