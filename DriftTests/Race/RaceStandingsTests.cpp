/**
 * @file RaceStandingsTests.cpp
 * @brief 順位表の並べ方（RaceStandings::SortInto）のテスト：進行度の順・同じ時は ID の順・定員より多い人・ゴールした車の並び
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
        entry.order.progress = progress;
        entry.order.id = clientId;
        return entry;
    }

    /// @brief ゴールした1人（finishTimeMs にゴールした）
    StandingsEntry MakeFinished(int slot, float progress, uint8_t clientId, uint32_t finishTimeMs)
    {
        StandingsEntry entry = MakeEntry(slot, progress, clientId);
        entry.order.isFinished = true;
        entry.order.finishTimeMs = finishTimeMs;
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

        TEST_METHOD(FinishedCarsKeepTheirFinishOrder)
        {
            // ゴールした後も車は走り続けるので、進行度は「後からゴールした人」や「まだ走っている人」の方が大きいことがある
            std::vector<StandingsEntry> entries = {
                MakeEntry(0, 3.6f, 1, true),        // まだゴールしていない（進行度は一番大きい）
                MakeFinished(1, 3.1f, 2, 2000),     // 2番目にゴール
                MakeFinished(2, 3.02f, 3, 1000),    // 最初にゴール（その後ゆっくり）
                MakeEntry(3, 2.5f, 4),
            };
            std::array<StandingRow, MAX_RACE_PLAYERS> rows{};

            RaceStandings::SortInto(entries, rows);

            Assert::AreEqual(2, rows[0].slot, L"最初にゴールした人が1位");
            Assert::AreEqual(1, rows[1].slot, L"次にゴールした人が2位");
            Assert::AreEqual(0, rows[2].slot, L"ゴールしていない人は、進行度が大きくても後ろ");
            Assert::AreEqual(3, rows[3].slot);
        }

        TEST_METHOD(SeenByMovesTheMeMarkToTheBot)
        {
            // 自分の画面の並び：1位 2P、2位 自分（1P）、3位 3P
            StandingsView mine;
            mine.count = 3;
            mine.localSlot = 0;
            mine.rows[0].slot = 1;
            mine.rows[1].slot = 0;
            mine.rows[1].isMe = true;
            mine.rows[1].isLocalPlayer = true;
            mine.rows[2].slot = 2;

            // 3P の bot（BOT 2）を自分として見る
            const StandingsView seen = RaceStandings::SeenBy(mine, 2, 2);

            Assert::AreEqual(2, seen.localSlot);
            Assert::AreEqual(1, seen.rows[0].slot, L"並びは変えない");
            Assert::IsFalse(seen.rows[1].isMe, L"この PC の人は、bot の視点では自分ではない");
            Assert::IsTrue(seen.rows[1].isLocalPlayer, L"この PC の人の印は残す（YOU と出す）");
            Assert::IsTrue(seen.rows[2].isMe);
            Assert::AreEqual(2, seen.rows[2].botNumber, L"自分の行に bot の番号を出す");
            Assert::AreEqual(0, seen.rows[0].botNumber);
            Assert::AreEqual(3, RaceStandings::RankOf(seen, 2), L"3P は3位");
        }

        TEST_METHOD(RankOfSomeoneNotInTheListIsZero)
        {
            StandingsView view;
            view.count = 1;
            view.rows[0].slot = 0;
            Assert::AreEqual(1, RaceStandings::RankOf(view, 0));
            Assert::AreEqual(0, RaceStandings::RankOf(view, 3));
        }
    };
}
