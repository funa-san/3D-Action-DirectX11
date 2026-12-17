/**
 * @file EventQueueTests.cpp
 * @brief 知らせをためて配る仕組み（EventQueue）のテスト
 * @details
 * このゲームで知らせを使ってよいのは「順番が毎回同じ」だから。なので、配る順番と配る時を中心に確かめる。
 * 知らせの種類は、本物のアイテムの知らせ（ItemEvents.h）を使う
 */
#include <CppUnitTest.h>

#include "Game/Item/ItemEvents.h"

#include <string>
#include <string_view>
#include <vector>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace EventQueueTests
{
    /// @brief 届いた順を文字で残す（"T1" は箱1に触れた、"R1" は箱1の結果）
    std::string Name(const ItemBoxTouched& e) { return "T" + std::to_string(e.boxId); }
    std::string Name(const ItemOutcomeDecided& e) { return "R" + std::to_string(e.outcome.boxId); }

    ItemOutcomeDecided Outcome(uint8_t boxId)
    {
        ItemOutcomeDecided decided;
        decided.outcome.boxId = boxId;
        return decided;
    }

    TEST_CLASS(DeliveryTests)
    {
    public:
        TEST_METHOD(NothingIsDeliveredUntilDispatch)
        {
            ItemEventQueue events;
            int received = 0;
            events.Subscribe<ItemBoxTouched>([&](const ItemBoxTouched&) { ++received; });

            events.Post(ItemBoxTouched{ 1, 100 });

            Assert::AreEqual(0, received, L"知らせた瞬間には受け手は動かない（物理や判定の順番を崩さない）");
            Assert::AreEqual(size_t{ 1 }, events.GetPendingCount());

            events.Dispatch();

            Assert::AreEqual(1, received, L"Dispatch で配られる");
            Assert::AreEqual(size_t{ 0 }, events.GetPendingCount());
        }

        TEST_METHOD(OnlySubscribersOfThatKindReceive)
        {
            ItemEventQueue events;
            int touched = 0;
            int decided = 0;
            events.Subscribe<ItemBoxTouched>([&](const ItemBoxTouched&) { ++touched; });
            events.Subscribe<ItemOutcomeDecided>([&](const ItemOutcomeDecided&) { ++decided; });

            events.Post(ItemBoxTouched{ 1, 100 });
            events.Dispatch();

            Assert::AreEqual(1, touched);
            Assert::AreEqual(0, decided, L"違う種類の受け手には届かない");
        }

        TEST_METHOD(ContentsArriveUnchanged)
        {
            ItemEventQueue events;
            ItemBoxTouched got;
            events.Subscribe<ItemBoxTouched>([&](const ItemBoxTouched& e) { got = e; });

            events.Post(ItemBoxTouched{ 7, 12345 });
            events.Dispatch();

            Assert::AreEqual(7, static_cast<int>(got.boxId));
            Assert::AreEqual(uint32_t{ 12345 }, got.touchLocalMs, L"時刻は知らせた時のまま（配るのが遅れても、残す時刻は変わらない）");
        }

        TEST_METHOD(EachEventIsDeliveredOnce)
        {
            ItemEventQueue events;
            int received = 0;
            events.Subscribe<ItemBoxTouched>([&](const ItemBoxTouched&) { ++received; });

            events.Post(ItemBoxTouched{ 1, 100 });
            events.Dispatch();
            events.Dispatch();

            Assert::AreEqual(1, received, L"配った知らせは次の Dispatch でもう一度は配られない");
        }

        TEST_METHOD(ClearDropsPendingEvents)
        {
            ItemEventQueue events;
            int received = 0;
            events.Subscribe<ItemBoxTouched>([&](const ItemBoxTouched&) { ++received; });

            events.Post(ItemBoxTouched{ 1, 100 });
            events.Clear();
            events.Dispatch();

            Assert::AreEqual(0, received);
        }
    };

    TEST_CLASS(OrderTests)
    {
    public:
        TEST_METHOD(EventsArriveInPostedOrderAcrossKinds)
        {
            ItemEventQueue events;
            std::vector<std::string> log;
            events.Subscribe<ItemBoxTouched>([&](const ItemBoxTouched& e) { log.push_back(Name(e)); });
            events.Subscribe<ItemOutcomeDecided>([&](const ItemOutcomeDecided& e) { log.push_back(Name(e)); });

            // ソロで箱に触れると、「触れた → 決まった」の順に知らせる
            events.Post(ItemBoxTouched{ 1, 100 });
            events.Post(Outcome(1));
            events.Post(ItemBoxTouched{ 2, 200 });
            events.Dispatch();

            const std::vector<std::string> expected = { "T1", "R1", "T2" };
            Assert::IsTrue(log == expected, L"種類が違っても、知らせた順に配る（リプレイの記録の並びが変わらない）");
        }

        TEST_METHOD(HandlersAreCalledInSubscribedOrder)
        {
            ItemEventQueue events;
            std::vector<std::string> log;
            events.Subscribe<ItemBoxTouched>([&](const ItemBoxTouched&) { log.push_back("first"); });
            events.Subscribe<ItemBoxTouched>([&](const ItemBoxTouched&) { log.push_back("second"); });

            events.Post(ItemBoxTouched{ 1, 100 });
            events.Dispatch();

            const std::vector<std::string> expected = { "first", "second" };
            Assert::IsTrue(log == expected, L"受け手は登録した順に呼ばれる（毎回同じ順番）");
        }

        TEST_METHOD(PostDuringDispatchWaitsForNextDispatch)
        {
            ItemEventQueue events;
            int decided = 0;

            // 触れたら、受け手がさらに「決まった」を知らせる（知らせが知らせを呼ぶ形）
            events.Subscribe<ItemBoxTouched>([&](const ItemBoxTouched& e) { events.Post(Outcome(e.boxId)); });
            events.Subscribe<ItemOutcomeDecided>([&](const ItemOutcomeDecided&) { ++decided; });

            events.Post(ItemBoxTouched{ 1, 100 });
            events.Dispatch();

            Assert::AreEqual(0, decided, L"配っている途中の知らせは、今回は配らない（知らせ合いが無限に続かない）");
            Assert::AreEqual(size_t{ 1 }, events.GetPendingCount());

            events.Dispatch();

            Assert::AreEqual(1, decided, L"次の Dispatch で配られる");
        }
    };

    TEST_CLASS(TraceTests)
    {
    public:
        TEST_METHOD(TraceShowsEachDeliveredEventAndItsHandlerCount)
        {
            ItemEventQueue events;
            std::vector<std::string> trace;
            events.SetTraceSink([&](std::string_view name, size_t handlerCount)
            {
                trace.push_back(std::string(name) + ":" + std::to_string(handlerCount));
            });
            events.Subscribe<ItemBoxTouched>([](const ItemBoxTouched&) {});
            events.Subscribe<ItemBoxTouched>([](const ItemBoxTouched&) {});

            events.Post(ItemBoxTouched{ 1, 100 });
            events.Post(Outcome(1));
            events.Dispatch();

            const std::vector<std::string> expected = { "ItemBoxTouched:2", "ItemOutcomeDecided:0" };
            Assert::IsTrue(trace == expected, L"配った順に名前と受け手の数が出る（受け手0は、誰も聞いていない知らせ）");
        }

        TEST_METHOD(NoTraceUntilSinkIsSet)
        {
            ItemEventQueue events;
            int received = 0;
            events.Subscribe<ItemBoxTouched>([&](const ItemBoxTouched&) { ++received; });

            events.Post(ItemBoxTouched{ 1, 100 });
            events.Dispatch();

            Assert::AreEqual(1, received, L"書き出し先が無くても、配る動きは変わらない");
        }
    };
}
