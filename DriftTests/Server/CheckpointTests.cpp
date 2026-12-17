/**
 * @file CheckpointTests.cpp
 * @brief コースを本当に走った人だけを完走と認めるか（CheckpointTracker と MatchRoom）のテスト
 * @details
 * 走らずに完走する嘘を弾くことと、回線の悪い正直な人を弾かないことの、両方を確かめる
 */
#include "Support/TestHelpers.h"
#include "Validation/CheckpointTracker.h"
#include "Room/MatchRoom.h"
#include "CourseRoad.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <iterator>
#include <limits>
#include <vector>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;
using TestHelpers::T0;

namespace CheckpointTests
{
    constexpr uint32_t CAR_HASH = 0x5321667E;
    constexpr float FINISH = MatchRoom::FINISH_PROGRESS;
    constexpr uint64_t PACKET_MS = 33; ///< 座標を送る間隔（30Hz）

    struct Point { float x, z; };

    /// @brief 本物のコースの中心線（map.json と同じ制御点を順につなぐ。スタート位置 (-2400, 0) から、走る順）
    std::vector<Point> MakeCourse()
    {
        std::vector<Point> course{ { -2400.0f, 0.0f } };
        for (size_t i = 1; i < CourseRoad::CONTROL_POINTS.size(); ++i)
        {
            course.push_back({ CourseRoad::CONTROL_POINTS[i].x, CourseRoad::CONTROL_POINTS[i].z });
        }
        return course;
    }
    const std::vector<Point> COURSE = MakeCourse();

    /**
     * @brief コースを走り、座標を送る時刻ごとに呼ぶ
     * @param laps 走る周の数
     * @param speedPerSec 速さ
     * @param goMs 走り始める時刻
     * @param onPacket 座標を送る時に呼ぶ（位置・時刻）
     * @return 走り終えた時刻
     */
    uint64_t Drive(int laps, float speedPerSec, uint64_t goMs, const std::function<void(Point, uint64_t)>& onPacket)
    {
        const size_t COUNT = COURSE.size();
        uint64_t nowMs = goMs;
        float walked = 0.0f; // 今の区間で進んだ距離

        for (size_t segment = 0; segment < COUNT * static_cast<size_t>(laps);)
        {
            const Point a = COURSE[segment % COUNT];
            const Point b = COURSE[(segment + 1) % COUNT];
            const float length = std::hypot(b.x - a.x, b.z - a.z);
            if (walked >= length)
            {
                walked -= length;
                ++segment;
                continue;
            }

            const float t = walked / length;
            onPacket({ a.x + (b.x - a.x) * t, a.z + (b.z - a.z) * t }, nowMs);
            walked += speedPerSec * static_cast<float>(PACKET_MS) / 1000.0f;
            nowMs += PACKET_MS;
        }
        return nowMs;
    }

    CheckpointTracker Started()
    {
        CheckpointTracker tracker;
        tracker.Start(COURSE_CHECKPOINTS, T0);
        return tracker;
    }

    TEST_CLASS(HonestDriverTests)
    {
    public:
        TEST_METHOD(DrivingTheWholeCourseIsAccepted)
        {
            CheckpointTracker tracker = Started();
            Drive(RACE_LAP_COUNT, 3450.0f, T0, [&](Point p, uint64_t now) { tracker.OnPosition(p.x, p.z, now); });

            Assert::IsTrue(tracker.IsCourseCompleted());
            Assert::AreEqual(FINISH, tracker.LimitProgress(FINISH));
        }

        TEST_METHOD(BoostingTheWholeWayIsAccepted)
        {
            CheckpointTracker tracker = Started();
            Drive(RACE_LAP_COUNT, 3450.0f * BOOST_MAX_SPEED_SCALE, T0, [&](Point p, uint64_t now) { tracker.OnPosition(p.x, p.z, now); });

            Assert::IsTrue(tracker.IsCourseCompleted());
        }

        // チェックポイントの上を走っている間の座標が、全部届かなかった（近くを走る約2秒）
        TEST_METHOD(LosingEveryPacketInsideTheCheckpointsIsAccepted)
        {
            CheckpointTracker tracker = Started();
            int lost = 0;

            // ゴールした後も走り続ける（1周多く走る。最後のチェックポイントを抜けた後の座標で、通ったと分かる）
            Drive(RACE_LAP_COUNT + 1, 3450.0f, T0, [&](Point p, uint64_t now)
                {
                    for (const CourseCheckpoint& checkpoint : COURSE_CHECKPOINTS)
                    {
                        if (std::hypot(p.x - checkpoint.posX, p.z - checkpoint.posZ) < COURSE_CHECKPOINT_RADIUS) { ++lost; return; }
                    }
                    tracker.OnPosition(p.x, p.z, now);
                });

            Assert::IsTrue(lost > 500);
            Assert::IsTrue(tracker.IsCourseCompleted());
        }

        // チェックポイントの置き場所が、実際に走る所に合っているか
        // （前は本人の走った記録 RecordedDrive で確かめていたが、記録は M字にする前のコースなので、今の道の中心線で確かめる）
        TEST_METHOD(EveryCheckpointIsOnTheRoad)
        {
            for (const CourseCheckpoint& checkpoint : COURSE_CHECKPOINTS)
            {
                const float distance = CourseRoad::DistanceToCenterLine(CourseRoad::OfficialCenterLine(), checkpoint.posX, checkpoint.posZ);
                // 中心線からのずれ ＋ 道の半分の幅 が半径より小さければ、道のどこを（端でも）走っても半径の中を通る
                Assert::IsTrue(distance + CourseRoad::ON_ROAD_DISTANCE < COURSE_CHECKPOINT_RADIUS, L"道の端を走っても通れる所に置く");
            }
        }

        TEST_METHOD(NoCheckpointsMeansNoLimit)
        {
            CheckpointTracker tracker;
            tracker.Start({}, T0);

            Assert::AreEqual(FINISH, tracker.LimitProgress(FINISH));
        }
    };

    TEST_CLASS(CheaterTests)
    {
    public:
        TEST_METHOD(StandingAtTheStartEarnsNothing)
        {
            CheckpointTracker tracker = Started();
            for (uint64_t ms = 0; ms < 120'000; ms += PACKET_MS) tracker.OnPosition(-2400.0f, 0.0f, T0 + ms);

            Assert::IsTrue(tracker.LimitProgress(FINISH) < 1.0f);
        }

        // 座標が届かない時間は大目に見るので、わざと間引いて、コースの真ん中から全部に届いたふりをする
        TEST_METHOD(StandingInTheMiddleAndSendingRarelyEarnsNothing)
        {
            for (const uint64_t intervalMs : { 1000, 2000, 5000, 9000 })
            {
                CheckpointTracker tracker = Started();
                for (uint64_t ms = 0; ms < 300'000; ms += intervalMs) tracker.OnPosition(0.0f, 3000.0f, T0 + ms);

                Assert::IsTrue(tracker.LimitProgress(FINISH) < 1.0f);
            }
        }

        TEST_METHOD(DrivingBackwardsDoesNotFinish)
        {
            CheckpointTracker tracker = Started();
            uint64_t now = T0;
            for (int lap = 0; lap < RACE_LAP_COUNT; ++lap)
            {
                for (size_t i = std::size(COURSE); i-- > 0; now += 2000) tracker.OnPosition(COURSE[i].x, COURSE[i].z, now);
            }

            Assert::IsFalse(tracker.IsCourseCompleted());
        }

        TEST_METHOD(TeleportingBetweenCheckpointsCannotBeatTheMinimumLapTime)
        {
            CheckpointTracker tracker = Started();
            uint64_t now = T0;
            while (!tracker.IsCourseCompleted() && now < T0 + 600'000)
            {
                for (const CourseCheckpoint& checkpoint : COURSE_CHECKPOINTS)
                {
                    tracker.OnPosition(checkpoint.posX, checkpoint.posZ, now);
                    now += PACKET_MS;
                }
            }

            Assert::IsTrue(now - T0 >= CheckpointTracker::MIN_LAP_MS * RACE_LAP_COUNT);
        }

        TEST_METHOD(UnfinishedLapCannotBeClaimed)
        {
            CheckpointTracker tracker = Started();
            Drive(RACE_LAP_COUNT - 1, 3450.0f, T0, [&](Point p, uint64_t now) { tracker.OnPosition(p.x, p.z, now); });

            // 2周は走ったので 2周台は認める。3周のゴールは、パケットに載せ直しても届かない
            Assert::AreEqual(2.5f, tracker.LimitProgress(2.5f));
            Assert::IsTrue(tracker.LimitProgress(FINISH) < FINISH);
            Assert::IsTrue(DequantizeRaceProgress(QuantizeRaceProgress(tracker.LimitProgress(FINISH))) < FINISH);
        }

        TEST_METHOD(PositionsBeforeGoDoNotCount)
        {
            CheckpointTracker tracker = Started();
            tracker.OnPosition(COURSE_CHECKPOINTS[0].posX, COURSE_CHECKPOINTS[0].posZ, T0 - 1);
            for (size_t i = 1; i < std::size(COURSE_CHECKPOINTS); ++i)
            {
                tracker.OnPosition(COURSE_CHECKPOINTS[i].posX, COURSE_CHECKPOINTS[i].posZ, T0 + i * 10'000);
            }

            Assert::IsTrue(tracker.LimitProgress(FINISH) < 1.0f);
        }
    };

    TEST_CLASS(MatchRoomTests)
    {
    public:
        /// @brief 2人の部屋で、全員の読み込みが終わる前の所まで進める
        static void StartLoading(MatchRoom& room)
        {
            room.SetCheckpoints(COURSE_CHECKPOINTS);
            for (const uint8_t id : { 1, 2 })
            {
                room.AddMember(id, CAR_HASH);
                room.SetReady(id, true);
            }
            Assert::IsTrue(room.TryStartRace(1, T0));
        }

        /// @brief 全員の読み込みを終えて、GO の時刻を決める
        static uint64_t BeginCountdown(MatchRoom& room)
        {
            for (const uint8_t id : { 1, 2 }) room.MarkLoaded(id);
            Assert::IsTrue(room.TryBeginCountdown(T0));
            return room.GetGoTimeMs();
        }

        TEST_METHOD(LyingAboutProgressDoesNotFinish)
        {
            MatchRoom room;
            StartLoading(room);
            const uint64_t go = BeginCountdown(room);

            // 走らずに「3周した」と送って、ゴールを報告する
            room.UpdatePosition(2, -2400.0f, 0.0f, go + 1000);
            const float accepted = room.UpdateProgress(2, FINISH, go + 1000);
            room.ReportFinish(2, 1000, go + 1000);

            Assert::IsTrue(accepted < 1.0f);
            Assert::IsFalse(room.GetMembers()[1].hasFinished);
        }

        TEST_METHOD(LyingBeforeGoDoesNotFinishRightAfterGo)
        {
            MatchRoom room;
            StartLoading(room);
            room.UpdateProgress(2, FINISH, T0);
            const uint64_t go = BeginCountdown(room);
            room.UpdateProgress(2, FINISH, go - 1);

            room.ReportFinish(2, 1, go + 1);

            Assert::IsFalse(room.GetMembers()[1].hasFinished);
        }

        // 走り切った人が、途中から「もうゴールした」と送り続けて、報告のタイムだけを縮めようとする
        TEST_METHOD(LyingAboutProgressDoesNotShortenTheFinishTime)
        {
            MatchRoom room;
            StartLoading(room);
            const uint64_t go = BeginCountdown(room);

            uint64_t lastCheckpointMs = 0;
            const uint64_t goal = Drive(RACE_LAP_COUNT, 3450.0f, go, [&](Point p, uint64_t now)
                {
                    room.UpdatePosition(2, p.x, p.z, now);
                    if (room.UpdateProgress(2, FINISH, now) < FINISH) lastCheckpointMs = now;
                });

            const uint32_t honestMs = static_cast<uint32_t>(goal - go);
            room.ReportFinish(2, honestMs - 14'000, goal);

            const MatchRoom::Member& member = room.GetMembers()[1];
            Assert::IsTrue(member.hasFinished);
            Assert::IsTrue(member.finishTimeMs >= static_cast<uint32_t>(lastCheckpointMs - go - MatchRoom::MAX_UPDATE_DELAY_MS));
            Assert::IsTrue(honestMs - member.finishTimeMs < 4000);
        }

        TEST_METHOD(HonestDriverFinishesWithTheReportedTime)
        {
            MatchRoom room;
            StartLoading(room);
            const uint64_t go = BeginCountdown(room);

            const uint64_t goal = Drive(RACE_LAP_COUNT, 3450.0f, go, [&](Point p, uint64_t now)
                {
                    room.UpdatePosition(1, p.x, p.z, now);
                    room.UpdateProgress(1, 2.5f, now);
                });
            Assert::AreEqual(FINISH, room.UpdateProgress(1, FINISH, goal));
            const uint32_t honestMs = static_cast<uint32_t>(goal - go);
            room.ReportFinish(1, honestMs, goal + 100);

            Assert::IsTrue(room.GetMembers()[0].hasFinished);
            Assert::AreEqual(honestMs, room.GetMembers()[0].finishTimeMs);
        }
    };
}
