/**
 * @file RaceStandingsTests.cpp
 * @brief 順位表の並べ方（RaceStandings::SortInto）のテスト：進行度の順・同じ時は ID の順・定員より多い人
 */
#include <CppUnitTest.h>

#include "Game/UI/RaceStandings.h"

#include <array>
#include <vector>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace RaceStandingsTests
{
    /// @brief 何Pか・進行度・ID だけを決めた1人
    StandingsEntry MakeEntry(int slot, float progress, uint8_t clientId, bool isMe = false)
    {
        StandingsEntry entry;
        entry.row.slot = slot;
        entry.row.isMe = isMe;
        entry.progress = progress;
        entry.clientId = clientId;
        return entry;
    }

    TEST_CLASS(RaceStandingsTest)
    {
    public:
        TEST_METHOD(SortsByProgressFromTheLeader)
        {
            std::vector<StandingsEntry> entries = {
                MakeEntry(0, 1.20f, 10, true),
                MakeEntry(1, 2.05f, 11),
                MakeEntry(2, 0.90f, 12),
            };
            std::array<StandingRow, MAX_RACE_PLAYERS> rows{};

            const int count = RaceStandings::SortInto(entries, rows);

            Assert::AreEqual(3, count);
            Assert::AreEqual(1, rows[0].slot, L"一番進んでいる人が先頭");
            Assert::AreEqual(0, rows[1].slot);
            Assert::IsTrue(rows[1].isMe, L"自分の行の印は並べ替えても残る");
            Assert::AreEqual(2, rows[2].slot);
        }

        TEST_METHOD(SameProgressPutsSmallerIdFirst)
        {
            // スタート前は全員の進行度が同じ。RaceManager::CalculateRank と同じく、ID の小さい方を前にする
            std::vector<StandingsEntry> entries = {
                MakeEntry(0, 0.0f, 7),
                MakeEntry(1, 0.0f, 3),
                MakeEntry(2, 0.0f, 5),
            };
            std::array<StandingRow, MAX_RACE_PLAYERS> rows{};

            RaceStandings::SortInto(entries, rows);

            Assert::AreEqual(1, rows[0].slot);
            Assert::AreEqual(2, rows[1].slot);
            Assert::AreEqual(0, rows[2].slot);
        }

        TEST_METHOD(DropsPeopleBeyondTheRoomCapacity)
        {
            // 通信の順番の都合で一瞬だけ定員より多く見えても、配列の外には書かない
            std::vector<StandingsEntry> entries;
            for (int i = 0; i <= MAX_RACE_PLAYERS; ++i)
            {
                entries.push_back(MakeEntry(i, static_cast<float>(i), static_cast<uint8_t>(i)));
            }
            std::array<StandingRow, MAX_RACE_PLAYERS> rows{};

            const int count = RaceStandings::SortInto(entries, rows);

            Assert::AreEqual(MAX_RACE_PLAYERS, count);
            Assert::AreEqual(MAX_RACE_PLAYERS, rows[0].slot, L"一番後ろの人が落ちる");
        }

        TEST_METHOD(SoloShowsOnlyMe)
        {
            std::vector<StandingsEntry> entries = { MakeEntry(0, 1.5f, 1, true) };
            std::array<StandingRow, MAX_RACE_PLAYERS> rows{};

            Assert::AreEqual(1, RaceStandings::SortInto(entries, rows), L"1人なら1行（順位表は2人以上の時だけ出る）");
            Assert::IsTrue(rows[0].isMe);
        }
    };
}
