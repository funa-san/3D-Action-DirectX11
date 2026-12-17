/**
 * @file ItemPickupTests.cpp
 * @brief アイテムの箱を取ったかの決め方のテスト（ItemPickup に偽物の通信を渡す）
 * @details
 * ItemPickup は IRaceNetwork だけを知るので、本物の通信の代わりに FakeRaceNetwork を渡して動かす。
 * オンラインかソロかも、時計合わせが済んだかも、テストが決める。サーバーもゲームの画面も要らない
 */
#include <CppUnitTest.h>

#include "Support/FakeRaceNetwork.h"
#include "Game/Item/ItemPickup.h"

#include <vector>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace Microsoft::VisualStudio::CppUnitTestFramework
{
    template <> inline std::wstring ToString<ItemSlotState>(const ItemSlotState& state)
    {
        return std::to_wstring(static_cast<int>(state));
    }

    template <> inline std::wstring ToString<ItemKind>(const ItemKind& kind)
    {
        return std::to_wstring(static_cast<int>(kind));
    }
}

namespace ItemPickupTests
{
    constexpr uint32_t T0 = 100'000;     ///< 触れた時刻（0 だと「まだ何も無い」と区別しにくいので、ずらす）
    constexpr uint32_t DICE_SEED = 1234; ///< ソロの乱数の種（毎回同じ結果にする）
    constexpr uint8_t ME = 1;
    constexpr uint8_t OTHER = 2;
    constexpr uint8_t BOX = 3;

    /// @brief サーバーが決めた結果を作る
    ItemOutcome MakeOutcome(std::optional<uint8_t> winner, uint8_t firstArrived, ItemKind kind = ItemKind::Dash)
    {
        ItemOutcome outcome;
        outcome.boxId = BOX;
        outcome.winnerId = winner;
        outcome.firstArrivedId = firstArrived;
        outcome.respawnLocalMs = T0 + 5000;
        outcome.itemKind = kind;
        return outcome;
    }

    TEST_CLASS(SoloTests)
    {
    public:
        TEST_METHOD(TouchDecidesOnTheSpotWithoutAskingTheServer)
        {
            FakeRaceNetwork network;
            network.myClientId = ME;
            ItemPickup pickup;
            pickup.Init(network, DICE_SEED);

            const std::optional<ItemOutcome> outcome = pickup.Touch(BOX, T0);

            Assert::IsTrue(outcome.has_value(), L"ソロはその場で決まる");
            Assert::IsTrue(network.sentItemClaims.empty(), L"ソロはサーバーに請求を送らない");
            Assert::AreEqual(ME, *outcome->winnerId, L"取ったのは自分");
            Assert::AreEqual(ME, outcome->firstArrivedId);
            Assert::AreEqual(T0 + ITEM_RESPAWN_MS, outcome->respawnLocalMs, L"箱は触れた時刻から決まった時間で戻る");
        }

        TEST_METHOD(ItemArrivesAfterTheGaugeEvenInSolo)
        {
            FakeRaceNetwork network;
            ItemPickup pickup;
            pickup.Init(network, DICE_SEED);
            const ItemKind kind = pickup.Touch(BOX, T0)->itemKind;

            pickup.Update(T0 + ItemSlot::PICKUP_SHOW_MS - 1);
            Assert::AreEqual(ItemSlotState::Picking, pickup.GetSlot().GetState(), L"ゲージの途中はまだ持っていない");

            pickup.Update(T0 + ItemSlot::PICKUP_SHOW_MS);
            Assert::AreEqual(ItemSlotState::Holding, pickup.GetSlot().GetState(), L"ゲージが終わったら持ち物に入る");
            Assert::AreEqual(kind, pickup.GetSlot().GetKind());
        }

        TEST_METHOD(SameSeedGivesSameItems)
        {
            // 種が同じなら、何が出るかの並びも同じ（テストを毎回同じ結果にできる）
            auto drawItems = [](uint32_t seed)
            {
                FakeRaceNetwork network;
                ItemPickup pickup;
                pickup.Init(network, seed);

                std::vector<ItemKind> kinds;
                for (uint32_t i = 0; i < 20; ++i)
                {
                    const uint32_t touchMs = T0 + i * 10'000;
                    pickup.Touch(BOX, touchMs);
                    pickup.Update(touchMs + ItemSlot::PICKUP_SHOW_MS);
                    kinds.push_back(*pickup.TryUse());
                }
                return kinds;
            };

            Assert::IsTrue(drawItems(DICE_SEED) == drawItems(DICE_SEED));
        }

        TEST_METHOD(CannotPickUpWhileHolding)
        {
            FakeRaceNetwork network;
            ItemPickup pickup;
            pickup.Init(network, DICE_SEED);
            pickup.Touch(BOX, T0);
            pickup.Update(T0 + ItemSlot::PICKUP_SHOW_MS);

            Assert::IsFalse(pickup.CanPickUp(), L"持っている間は次の箱を取れない");
            pickup.TryUse();
            Assert::IsTrue(pickup.CanPickUp(), L"使えばまた取れる");
        }
    };

    TEST_CLASS(OnlineTests)
    {
    public:
        /// @brief オンラインで、自分が箱に触れたところまで進める
        static void TouchOnline(FakeRaceNetwork& network, ItemPickup& pickup)
        {
            network.isOnline = true;
            network.myClientId = ME;
            network.raceSlots = { { ME, 0 }, { OTHER, 1 } };
            pickup.Init(network, DICE_SEED);
            Assert::IsFalse(pickup.Touch(BOX, T0).has_value(), L"オンラインはその場では決まらない");
        }

        TEST_METHOD(TouchSendsAClaimWithTheTouchTime)
        {
            FakeRaceNetwork network;
            ItemPickup pickup;
            TouchOnline(network, pickup);

            Assert::AreEqual(size_t{ 1 }, network.sentItemClaims.size(), L"請求を1回だけ送る");
            Assert::AreEqual(BOX, network.sentItemClaims[0].boxId);
            Assert::AreEqual(T0, network.sentItemClaims[0].touchLocalMs, L"触れた時刻を送る（サーバーはこの時刻で決める）");
        }

        TEST_METHOD(WaitsForTheServerEvenAfterTheGauge)
        {
            FakeRaceNetwork network;
            ItemPickup pickup;
            TouchOnline(network, pickup);

            pickup.Update(T0 + ItemSlot::PICKUP_SHOW_MS);
            Assert::AreEqual(ItemSlotState::Picking, pickup.GetSlot().GetState(), L"確定が来るまでは持ち物に入らない");
        }

        TEST_METHOD(WinningGivesTheItemTheServerChose)
        {
            FakeRaceNetwork network;
            ItemPickup pickup;
            TouchOnline(network, pickup);

            const ItemBoxChange change = pickup.ApplyOutcome(MakeOutcome(ME, ME, ItemKind::Oil), T0 + 100);
            pickup.Update(T0 + ItemSlot::PICKUP_SHOW_MS);

            Assert::IsTrue(change.isTaken, L"箱は戻る時刻まで隠す");
            Assert::AreEqual(T0 + 5000, change.respawnLocalMs, L"戻る時刻はサーバーが決めた時刻");
            Assert::AreEqual(ItemSlotState::Holding, pickup.GetSlot().GetState());
            Assert::AreEqual(ItemKind::Oil, pickup.GetSlot().GetKind(), L"何が出るかはサーバーが決める");
        }

        TEST_METHOD(TakenByOtherShowsLost)
        {
            FakeRaceNetwork network;
            ItemPickup pickup;
            TouchOnline(network, pickup);

            const ItemBoxChange change = pickup.ApplyOutcome(MakeOutcome(OTHER, OTHER), T0 + 100);

            Assert::IsTrue(change.isTaken, L"ほかの人が取った箱も隠す");
            Assert::AreEqual(ItemSlotState::Lost, pickup.GetSlot().GetState(), L"「取られた！」を出す");
        }

        TEST_METHOD(NobodyWinsPutsTheBoxBack)
        {
            FakeRaceNetwork network;
            ItemPickup pickup;
            TouchOnline(network, pickup);

            const ItemBoxChange change = pickup.ApplyOutcome(MakeOutcome(std::nullopt, ME), T0 + 100);

            Assert::IsFalse(change.isTaken, L"誰も取っていなければ箱を出し直す");
            Assert::AreEqual(ItemSlotState::Empty, pickup.GetSlot().GetState(), L"何も出さずに戻す");
        }

        TEST_METHOD(NoticeWhenTheTouchTimeChangesTheWinner)
        {
            FakeRaceNetwork network;
            ItemPickup pickup;
            TouchOnline(network, pickup);
            const uint32_t now = T0 + 100;

            // 届いたのは自分が先だが、触れたのは相手が先だった
            pickup.ApplyOutcome(MakeOutcome(OTHER, ME), now);

            const std::optional<ItemDecisionNotice> notice = pickup.GetNotice(now);
            Assert::IsTrue(notice.has_value(), L"取った人が変わった時は知らせる");
            Assert::AreEqual(2, notice->winnerSlot, L"取った人は 2P");
            Assert::AreEqual(1, notice->firstArrivedSlot, L"届いた順なら 1P");
            Assert::IsFalse(pickup.GetNotice(now + ItemPickup::NOTICE_SHOW_MS).has_value(), L"決まった時間で消える");
        }

        TEST_METHOD(NoNoticeWhenTheFirstArrivalWins)
        {
            FakeRaceNetwork network;
            ItemPickup pickup;
            TouchOnline(network, pickup);

            pickup.ApplyOutcome(MakeOutcome(ME, ME), T0 + 100);

            Assert::IsFalse(pickup.GetNotice(T0 + 100).has_value(), L"届いた順と同じ人なら知らせない");
        }
    };

    TEST_CLASS(EnabledTests)
    {
    public:
        TEST_METHOD(SoloIsAlwaysEnabled)
        {
            FakeRaceNetwork network;
            network.isClockSynced = false;
            ItemPickup pickup;
            pickup.Init(network, DICE_SEED);

            Assert::IsTrue(pickup.IsEnabled(), L"ソロは時計合わせが要らない");
        }

        TEST_METHOD(OnlineWaitsForTheClock)
        {
            FakeRaceNetwork network;
            network.isOnline = true;
            network.isClockSynced = false;
            ItemPickup pickup;
            pickup.Init(network, DICE_SEED);

            Assert::IsFalse(pickup.IsEnabled(), L"時計合わせの前は、触れた時刻をサーバー時刻に直せない");

            network.isClockSynced = true;
            Assert::IsTrue(pickup.IsEnabled());
        }

        TEST_METHOD(DisabledBeforeInit)
        {
            ItemPickup pickup;
            Assert::IsFalse(pickup.IsEnabled(), L"窓口を受け取る前は使えない");
        }
    };
}
