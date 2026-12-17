/**
 * @file MatchRoomTests.cpp
 * @brief 部屋と試合の進行（DriftGameServer/MatchRoom）のテスト
 * @details
 * 入室・開始・GO・ゴール・着順は、すべてサーバーだけが決める。
 * 「クライアントの報告をそのまま信じない」部分（ゴールタイムの丸めと、進行度での確認）を中心に確かめる
 */
#include "Support/TestHelpers.h"
#include "Room/MatchRoom.h"

#include <initializer_list>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;
using TestHelpers::T0;

namespace MatchRoomTests
{
    constexpr uint32_t CAR_HASH = 0x5321667E;
    constexpr float FINISH = MatchRoom::FINISH_PROGRESS;

    /**
     * @brief 部屋に入れて全員を準備完了にし、先頭の人（ホスト）が開始して、全員の読み込みが終わった所まで進める
     * @return GO のサーバー時刻
     */
    uint64_t StartRace(MatchRoom& room, std::initializer_list<uint8_t> ids, uint64_t nowMs = T0)
    {
        for (const uint8_t id : ids)
        {
            room.AddMember(id, CAR_HASH);
            room.SetReady(id, true);
        }
        Assert::IsTrue(room.TryStartRace(*ids.begin(), nowMs));

        for (const uint8_t id : ids) room.MarkLoaded(id);
        Assert::IsTrue(room.TryBeginCountdown(nowMs));
        return room.GetGoTimeMs();
    }

    /// @brief 部屋の参加者を ID で探す
    const MatchRoom::Member& FindMember(const MatchRoom& room, uint8_t id)
    {
        const MatchRoom::Member* found = nullptr;
        for (const MatchRoom::Member& member : room.GetMembers())
        {
            if (member.id == id) found = &member;
        }
        Assert::IsNotNull(found, L"member not found");
        return *found;
    }

    TEST_CLASS(JoinTests)
    {
    public:
        TEST_METHOD(RejectsWhenRoomIsFull)
        {
            MatchRoom room;
            for (uint8_t id = 1; id <= MatchRoom::MAX_MEMBERS; ++id) room.AddMember(id, CAR_HASH);

            JoinRejectReason reason{};
            Assert::IsFalse(room.CanJoin(CAR_HASH, reason));
            Assert::IsTrue(reason == JoinRejectReason::RoomFull);
        }

        TEST_METHOD(RejectsDuringRace)
        {
            MatchRoom room;
            StartRace(room, { 1 });

            JoinRejectReason reason{};
            Assert::IsFalse(room.CanJoin(CAR_HASH, reason));
            Assert::IsTrue(reason == JoinRejectReason::RaceInProgress);
        }

        TEST_METHOD(FirstMemberDecidesCarSettings)
        {
            // 公式の値が無い時は、最初に入った人の車の性能がこの部屋の基準になる（全員が同じ物理で先読みするため）
            MatchRoom room;
            JoinRejectReason reason{};
            Assert::IsTrue(room.CanJoin(0x11111111, reason));
            room.AddMember(1, 0x11111111);

            Assert::IsTrue(room.CanJoin(0x11111111, reason));
            Assert::IsFalse(room.CanJoin(0x22222222, reason));
            Assert::IsTrue(reason == JoinRejectReason::CarSettingsMismatch);
        }

        TEST_METHOD(OfficialCarSettingsApplyEvenToFirstMember)
        {
            // 公式の値があれば、改造した人がホストになって基準を決めることはできない
            MatchRoom room;
            room.SetOfficialCarParamsHash(CAR_HASH);

            JoinRejectReason reason{};
            Assert::IsFalse(room.CanJoin(0x22222222, reason));
            Assert::IsTrue(room.CanJoin(CAR_HASH, reason));
        }
    };

    TEST_CLASS(StartTests)
    {
    public:
        TEST_METHOD(OnlyHostCanStart)
        {
            MatchRoom room;
            for (const uint8_t id : { 1, 2 })
            {
                room.AddMember(id, CAR_HASH);
                room.SetReady(id, true);
            }

            Assert::IsFalse(room.TryStartRace(2, T0));
            Assert::IsTrue(room.TryStartRace(1, T0));
            Assert::AreEqual(MatchPhase::InRace, room.GetPhase());
        }

        TEST_METHOD(EveryoneMustBeReady)
        {
            MatchRoom room;
            room.AddMember(1, CAR_HASH);
            room.AddMember(2, CAR_HASH);
            room.SetReady(1, true);

            Assert::IsFalse(room.TryStartRace(1, T0));
        }

        TEST_METHOD(CountdownWaitsForEveryoneToLoad)
        {
            MatchRoom room;
            for (const uint8_t id : { 1, 2 })
            {
                room.AddMember(id, CAR_HASH);
                room.SetReady(id, true);
            }
            room.TryStartRace(1, T0);

            room.MarkLoaded(1);
            Assert::IsFalse(room.TryBeginCountdown(T0 + 100));

            room.MarkLoaded(2);
            Assert::IsTrue(room.TryBeginCountdown(T0 + 200));
            Assert::AreEqual(T0 + 200 + MatchRoom::RACE_START_DELAY_MS, room.GetGoTimeMs());

            // GO の時刻は1レースに1回だけ決める
            Assert::IsFalse(room.TryBeginCountdown(T0 + 300));
        }

        TEST_METHOD(CountdownStartsWithoutSlowLoaderAfterTimeout)
        {
            // 読み込みの遅い1人を待ち続けて、他の全員を止めない
            MatchRoom room;
            for (const uint8_t id : { 1, 2 })
            {
                room.AddMember(id, CAR_HASH);
                room.SetReady(id, true);
            }
            room.TryStartRace(1, T0);
            room.MarkLoaded(1);

            Assert::IsFalse(room.TryBeginCountdown(T0 + MatchRoom::LOAD_TIMEOUT_MS - 1));
            Assert::IsTrue(room.TryBeginCountdown(T0 + MatchRoom::LOAD_TIMEOUT_MS));
        }
    };

    TEST_CLASS(FinishTests)
    {
    public:
        TEST_METHOD(ReportAloneDoesNotFinish)
        {
            // ゴールの報告は自己申告。車の進行度がゴールに届くまでは完走にしない
            MatchRoom room;
            const uint64_t go = StartRace(room, { 1 });

            room.UpdateProgress(1, 2.5f, go + 50'000);
            Assert::IsTrue(room.ReportFinish(1, 50'000, go + 50'000));
            Assert::IsFalse(FindMember(room, 1).hasFinished);

            room.UpdateProgress(1, FINISH, go + 50'100);
            Assert::IsTrue(FindMember(room, 1).hasFinished);
        }

        TEST_METHOD(ReportedTimeCannotExceedElapsedTime)
        {
            MatchRoom room;
            const uint64_t go = StartRace(room, { 1 });

            room.ReportFinish(1, 999'999, go + 10'000);
            Assert::AreEqual(10'000u, FindMember(room, 1).reportedTimeMs);
        }

        TEST_METHOD(LateReportIsTreatedAsSlowerTime)
        {
            // 報告を遅らせて届けても、届くまでの遅れの上限より前にゴールしたことにはならない
            MatchRoom room;
            const uint64_t go = StartRace(room, { 1 });

            room.ReportFinish(1, 1'000, go + 20'000);
            Assert::AreEqual(static_cast<uint32_t>(20'000 - MatchRoom::MAX_REPORT_DELAY_MS), FindMember(room, 1).reportedTimeMs);
        }

        TEST_METHOD(ProgressHistoryCorrectsTooFastReport)
        {
            // 60秒の時点ではまだゴール前の進行度を送っていたのに、30秒でゴールしたと報告してきた。
            // 「まだゴール前だった最後の時刻」より前にはゴールできないので、タイムを直す
            MatchRoom room;
            const uint64_t go = StartRace(room, { 1 });

            room.UpdateProgress(1, FINISH - 0.01f, go + 60'000);
            room.ReportFinish(1, 30'000, go + 60'100);
            room.UpdateProgress(1, FINISH, go + 60'150);

            const MatchRoom::Member& member = FindMember(room, 1);
            Assert::IsTrue(member.hasFinished);
            Assert::AreEqual(static_cast<uint32_t>(60'000 - MatchRoom::MAX_UPDATE_DELAY_MS), member.finishTimeMs);
        }

        TEST_METHOD(ResultOrdersFinishersByTimeThenOthersByProgress)
        {
            MatchRoom room;
            const uint64_t go = StartRace(room, { 1, 2, 3 });

            room.UpdateProgress(1, 2.0f, go + 30'000);
            room.UpdateProgress(2, 2.0f, go + 30'000);
            room.UpdateProgress(3, 1.0f, go + 30'000);

            room.UpdateProgress(2, FINISH, go + 40'000);
            room.ReportFinish(2, 40'000, go + 40'000);
            room.UpdateProgress(1, FINISH, go + 50'000);
            room.ReportFinish(1, 50'000, go + 50'000);
            room.UpdateProgress(3, 2.5f, go + 50'000);

            // 3 はゴールしていないので、1位のゴールから決まった時間が経つまで結果は出ない
            PacketRaceResult result{};
            Assert::IsFalse(room.TryBuildResult(go + 40'000 + MatchRoom::FINISH_WINDOW_MS - 1, result));
            Assert::IsTrue(room.TryBuildResult(go + 40'000 + MatchRoom::FINISH_WINDOW_MS, result));

            Assert::AreEqual(3, static_cast<int>(result.entryCount));
            Assert::AreEqual(2, static_cast<int>(result.entries[0].clientId));
            Assert::AreEqual(1, static_cast<int>(result.entries[1].clientId));
            Assert::AreEqual(3, static_cast<int>(result.entries[2].clientId));
            Assert::AreEqual(DNF_TIME_MS, result.entries[2].finishTimeMs);

            // 結果は1レースに1回だけ
            Assert::IsFalse(room.TryBuildResult(go + 200'000, result));
        }

        TEST_METHOD(ResultComesEarlyWhenEveryoneFinished)
        {
            MatchRoom room;
            const uint64_t go = StartRace(room, { 1, 2 });

            for (const uint8_t id : { 1, 2 })
            {
                room.UpdateProgress(id, FINISH, go + 40'000);
                room.ReportFinish(id, 40'000, go + 40'000);
            }

            PacketRaceResult result{};
            Assert::IsFalse(room.TryBuildResult(go + 40'000, result));
            Assert::IsTrue(room.TryBuildResult(go + 40'000 + MatchRoom::ALL_FINISHED_DELAY_MS, result));
        }
    };

    TEST_CLASS(LobbyTests)
    {
    public:
        TEST_METHOD(ReturnsToLobbyWhenEveryoneIsBack)
        {
            MatchRoom room;
            StartRace(room, { 1, 2 });

            room.ReturnToLobby(1);
            Assert::AreEqual(MatchPhase::InRace, room.GetPhase());

            room.ReturnToLobby(2);
            Assert::AreEqual(MatchPhase::Lobby, room.GetPhase());
            Assert::IsFalse(FindMember(room, 1).isReady);
        }

        TEST_METHOD(LeavingLastRacerReturnsToLobby)
        {
            // リザルト画面に残っていた最後の1人が切断しても、部屋がレース中のまま固まらない
            MatchRoom room;
            StartRace(room, { 1, 2 });

            room.ReturnToLobby(1);
            room.RemoveMember(2);
            Assert::AreEqual(MatchPhase::Lobby, room.GetPhase());
        }
    };
}
