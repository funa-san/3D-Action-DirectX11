/**
 * @file RoomSelectorTests.cpp
 * @brief 入る部屋の選び方と部屋の一覧（DriftGameServer/RoomSelector）のテスト
 * @details
 * 部屋は決まった数だけあり、レース中の部屋と満員の部屋には入れない。
 * おまかせは人の多い部屋から埋める（ばらばらの部屋に1人ずつ入って、誰も始められない状態にしない）
 */
#include "Support/TestHelpers.h"
#include "Room/RoomSelector.h"

#include <initializer_list>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;
using TestHelpers::T0;

namespace RoomSelectorTests
{
    constexpr uint32_t CAR_HASH = 0x5321667E;
    constexpr uint32_t OTHER_CAR_HASH = 0x12345678;

    /// @brief 部屋に人を入れる
    void Fill(MatchRoom& room, std::initializer_list<uint8_t> ids, uint32_t carParamsHash = CAR_HASH)
    {
        for (const uint8_t id : ids) room.AddMember(id, carParamsHash);
    }

    /// @brief 部屋に人を入れ、全員を準備完了にしてレースを始める（レース中の部屋にする）
    void StartRace(MatchRoom& room, std::initializer_list<uint8_t> ids)
    {
        for (const uint8_t id : ids)
        {
            room.AddMember(id, CAR_HASH);
            room.SetReady(id, true);
        }
        Assert::IsTrue(room.TryStartRace(*ids.begin(), T0));
    }

    /// @brief 部屋を選び、選ばれた番号を返す（入れなければ -1。理由は outReason）
    int PickRoom(const RoomArray& rooms, uint8_t requested, JoinRejectReason& outReason, uint32_t carParamsHash = CAR_HASH)
    {
        const std::optional<uint8_t> picked = RoomSelector::Pick(rooms, requested, carParamsHash, outReason);
        return picked ? static_cast<int>(*picked) : -1;
    }

    TEST_CLASS(RoomSelectorTests)
    {
    public:
        TEST_METHOD(AutoPicksRoomWithMostPlayers)
        {
            // 人の多い部屋から埋める。空いている部屋に1人ずつ入ると、誰も一緒に走れない
            RoomArray rooms;
            Fill(rooms[0], { 1 });
            Fill(rooms[1], { 2, 3 });

            JoinRejectReason reason;
            Assert::AreEqual(1, PickRoom(rooms, NO_ROOM, reason));
        }

        TEST_METHOD(AutoPicksLowestNumberWhenTied)
        {
            // どの端末から見ても同じ部屋になるよう、同じ人数なら番号の小さい方
            RoomArray rooms;
            JoinRejectReason reason;
            Assert::AreEqual(0, PickRoom(rooms, NO_ROOM, reason));
        }

        TEST_METHOD(AutoSkipsRacingAndFullRooms)
        {
            // レース中の部屋がいくら人が多くても、そこには入れない。別の部屋で次のレースを始められる
            RoomArray rooms;
            Fill(rooms[0], { 1, 2, 3, 4 });
            StartRace(rooms[1], { 5, 6, 7 });
            Fill(rooms[3], { 8 });

            JoinRejectReason reason;
            Assert::AreEqual(3, PickRoom(rooms, NO_ROOM, reason));
        }

        TEST_METHOD(AutoSaysRaceInProgressWhenEveryRoomIsRacing)
        {
            // 全部の部屋がレース中なら「レース中」と返す（待てば入れると分かる）
            RoomArray rooms;
            for (uint8_t i = 0; i < ROOM_COUNT; ++i) StartRace(rooms[i], { static_cast<uint8_t>(10 + i) });

            JoinRejectReason reason;
            Assert::AreEqual(-1, PickRoom(rooms, NO_ROOM, reason));
            Assert::AreEqual(static_cast<int>(JoinRejectReason::RaceInProgress), static_cast<int>(reason));
        }

        TEST_METHOD(AutoSaysRoomFullWhenReasonsDiffer)
        {
            RoomArray rooms;
            Fill(rooms[0], { 1, 2, 3, 4 });
            Fill(rooms[1], { 5, 6, 7, 8 });
            StartRace(rooms[2], { 9 });
            StartRace(rooms[3], { 10 });

            JoinRejectReason reason;
            Assert::AreEqual(-1, PickRoom(rooms, NO_ROOM, reason));
            Assert::AreEqual(static_cast<int>(JoinRejectReason::RoomFull), static_cast<int>(reason));
        }

        TEST_METHOD(ChosenRoomIsCheckedOnItsOwn)
        {
            // 指定された部屋に入れなければ、空いている別の部屋に勝手に入れない（本人が選んだ部屋と違う所に入ってしまう）
            RoomArray rooms;
            StartRace(rooms[2], { 1 });

            JoinRejectReason reason;
            Assert::AreEqual(-1, PickRoom(rooms, 2, reason));
            Assert::AreEqual(static_cast<int>(JoinRejectReason::RaceInProgress), static_cast<int>(reason));
            Assert::AreEqual(3, PickRoom(rooms, 3, reason));
        }

        TEST_METHOD(CarSettingsAreComparedWithThatRoom)
        {
            // 公式の値が無い時は、部屋ごとに最初の人の値が基準。違う設定の人は、その部屋には入れないが空の部屋なら入れる
            RoomArray rooms;
            Fill(rooms[0], { 1 }, CAR_HASH);

            JoinRejectReason reason;
            Assert::AreEqual(-1, PickRoom(rooms, 0, reason, OTHER_CAR_HASH));
            Assert::AreEqual(static_cast<int>(JoinRejectReason::CarSettingsMismatch), static_cast<int>(reason));
            Assert::AreEqual(1, PickRoom(rooms, 1, reason, OTHER_CAR_HASH));

            // おまかせでも、設定の合わない部屋は選ばない
            Assert::AreEqual(1, PickRoom(rooms, NO_ROOM, reason, OTHER_CAR_HASH));
        }

        TEST_METHOD(RejectsRoomNumberThatDoesNotExist)
        {
            // 届いた番号はそのまま配列の添字にしない（範囲の外を読むことになる）
            RoomArray rooms;
            JoinRejectReason reason;
            Assert::AreEqual(-1, PickRoom(rooms, static_cast<uint8_t>(ROOM_COUNT), reason));
        }

        TEST_METHOD(ListShowsCountsAndRacing)
        {
            RoomArray rooms;
            Fill(rooms[0], { 1, 2 });
            StartRace(rooms[2], { 3 });

            const PacketRoomList list = RoomSelector::BuildList(rooms);
            Assert::AreEqual(2, static_cast<int>(list.rooms[0].memberCount));
            Assert::AreEqual(0, static_cast<int>(list.rooms[0].isRacing));
            Assert::AreEqual(0, static_cast<int>(list.rooms[1].memberCount));
            Assert::AreEqual(1, static_cast<int>(list.rooms[2].isRacing));
        }

        TEST_METHOD(ListChangeIsDetected)
        {
            // 一覧は変わった時だけ配る。人が入れば変わったと分かる
            RoomArray rooms;
            const PacketRoomList before = RoomSelector::BuildList(rooms);
            Assert::IsTrue(RoomSelector::IsSameList(before, RoomSelector::BuildList(rooms)));

            Fill(rooms[1], { 1 });
            Assert::IsFalse(RoomSelector::IsSameList(before, RoomSelector::BuildList(rooms)));
        }
    };
}
