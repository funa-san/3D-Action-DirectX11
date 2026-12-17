/**
 * @file OilTests.cpp
 * @brief オイルのテスト（サーバーの判定 OilRegistry と、画面側の一覧と踏んだかの判定 OilSpots）
 * @details どちらも通信も時計も持たないので、時刻を引数で渡して「効き始める前」「消えた後」「時刻の一周」を作る
 */
#include "Support/TestHelpers.h"
#include "Item/OilRegistry.h"
#include "Game/Item/OilSpots.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace OilTests
{
    constexpr uint32_t NOW = 500'000;

    /// @brief 必ずオイルを持たせる（サイコロの結果に頼らないよう、出るまで振る）
    void GiveOil(OilRegistry& registry, uint8_t clientId)
    {
        for (int i = 0; i < 200; ++i)
        {
            if (registry.GiveItem(clientId) == ItemKind::Oil) return;
        }
        Assert::Fail(L"200 回振ってもオイルが出なかった");
    }

    TEST_CLASS(OilRegistryTests)
    {
    public:
        TEST_METHOD(CannotPlaceWithoutHoldingOil)
        {
            OilRegistry registry(1);
            Assert::IsFalse(registry.Place(1, NOW, NOW).has_value(), L"何も持っていなければ置けない");
        }

        TEST_METHOD(PlacingUsesUpTheOil)
        {
            OilRegistry registry(1);
            GiveOil(registry, 1);

            const std::optional<OilRecord> oil = registry.Place(1, NOW, NOW);
            Assert::IsTrue(oil.has_value());
            Assert::AreEqual(NOW + OIL_ARM_MS, oil->activeMs, L"置いてから決まった時間で効き始める");
            Assert::AreEqual(NOW + OIL_ARM_MS + OIL_LIFETIME_MS, oil->expireMs);
            Assert::IsFalse(registry.Place(1, NOW, NOW).has_value(), L"置いたら持ち物は無くなる");
        }

        TEST_METHOD(OldOrFuturePlaceTimeIsPulledNearArrival)
        {
            OilRegistry registry(1);

            // 置いた時刻をずっと古く偽っても、受け取った時刻から ITEM_MAX_CLAIM_AGE_MS 前までに寄せる（置いた瞬間から効かせない）
            GiveOil(registry, 1);
            const std::optional<OilRecord> old = registry.Place(1, NOW - 10'000, NOW);
            Assert::AreEqual(NOW - ITEM_MAX_CLAIM_AGE_MS + OIL_ARM_MS, old->activeMs);

            // 未来の時刻は今にする
            GiveOil(registry, 1);
            const std::optional<OilRecord> future = registry.Place(1, NOW + 5'000, NOW);
            Assert::AreEqual(NOW + OIL_ARM_MS, future->activeMs);
        }

        TEST_METHOD(HitIsAcceptedOnlyWhileActive)
        {
            OilRegistry registry(1);
            GiveOil(registry, 1);
            const OilRecord oil = *registry.Place(1, NOW, NOW);

            // 時計合わせの誤差の分だけは前後に広げて認める。それより外は効いていない
            Assert::IsTrue(OilHitStatus::NotActive == registry.Hit(2, oil.oilId, oil.activeMs - OIL_HIT_TIME_TOLERANCE_MS - 1));
            Assert::IsTrue(OilHitStatus::NotActive == registry.Hit(2, oil.oilId, oil.expireMs + OIL_HIT_TIME_TOLERANCE_MS));
            Assert::IsTrue(OilHitStatus::Accepted == registry.Hit(2, oil.oilId, oil.activeMs + 1000));
        }

        TEST_METHOD(EachPlayerSlipsOnlyOncePerOil)
        {
            OilRegistry registry(1);
            GiveOil(registry, 1);
            const OilRecord oil = *registry.Place(1, NOW, NOW);
            const uint32_t t = oil.activeMs + 100;

            Assert::IsTrue(OilHitStatus::Accepted == registry.Hit(2, oil.oilId, t));
            Assert::IsTrue(OilHitStatus::AlreadyHit == registry.Hit(2, oil.oilId, t + 50));

            // 残り続けるので、ほかの人も滑る（取り合いにならない）。置いた本人も踏めば滑る
            Assert::IsTrue(OilHitStatus::Accepted == registry.Hit(3, oil.oilId, t + 50));
            Assert::IsTrue(OilHitStatus::Accepted == registry.Hit(1, oil.oilId, t + 60));
        }

        TEST_METHOD(UnknownOrExpiredOilIsRejected)
        {
            OilRegistry registry(1);
            Assert::IsTrue(OilHitStatus::UnknownOil == registry.Hit(2, 999, NOW));

            GiveOil(registry, 1);
            const OilRecord oil = *registry.Place(1, NOW, NOW);
            registry.RemoveExpired(oil.expireMs + OIL_HIT_TIME_TOLERANCE_MS + ITEM_MAX_CLAIM_AGE_MS);
            Assert::AreEqual(size_t(0), registry.GetOilCount());
            Assert::IsTrue(OilHitStatus::UnknownOil == registry.Hit(2, oil.oilId, oil.activeMs + 10));
        }

        TEST_METHOD(ResetClearsHeldItemsAndOils)
        {
            OilRegistry registry(1);
            GiveOil(registry, 1);
            registry.Place(1, NOW, NOW);
            GiveOil(registry, 1);

            registry.Reset();
            Assert::AreEqual(size_t(0), registry.GetOilCount());
            Assert::IsFalse(registry.GetHeld(1).has_value());
        }

        TEST_METHOD(DiceGivesBothKinds)
        {
            // 同じ種なら同じ並び。どちらも出ること（片方しか出ない割合の間違いに気づく）
            OilRegistry registry(42);
            int oils = 0;
            for (int i = 0; i < 1000; ++i)
            {
                if (registry.GiveItem(1) == ItemKind::Oil) ++oils;
            }
            Assert::IsTrue(oils > 350 && oils < 650, L"だいたい OIL_CHANCE_PERCENT の割合で出る");
        }
    };

    TEST_CLASS(OilSpotsTests)
    {
    public:
        TEST_METHOD(OwnOilGetsServerIdAndTimes)
        {
            OilSpots spots;
            spots.AddOwn(1, 7, { 100.0f, 0.0f, 200.0f }, NOW);
            Assert::IsFalse(spots.GetSpots()[0].oilId.has_value(), L"返事が来るまで番号は無い");

            // サーバーの返事（同じ placeSeq）で、番号と時刻がサーバーのものになる。2つには増えない
            OilPlacement placement;
            placement.oilId = 33;
            placement.ownerId = 1;
            placement.placeSeq = 7;
            placement.activeLocalMs = NOW + 350;
            placement.expireLocalMs = NOW + 350 + OIL_LIFETIME_MS;
            spots.Apply(placement, 1, NOW + 80);

            Assert::AreEqual(size_t(1), spots.GetSpots().size());
            Assert::AreEqual(uint16_t(33), *spots.GetSpots()[0].oilId);
            Assert::AreEqual(NOW + 350, spots.GetSpots()[0].activeLocalMs);
            Assert::AreEqual(NOW, spots.GetSpots()[0].appearLocalMs, L"広がる演出は、置いた時から続ける");
        }

        TEST_METHOD(OthersOilAppearsWhenItArrives)
        {
            OilSpots spots;
            OilPlacement placement;
            placement.oilId = 5;
            placement.ownerId = 2;
            placement.activeLocalMs = NOW + 100;
            placement.expireLocalMs = NOW + 100 + OIL_LIFETIME_MS;
            spots.Apply(placement, 1, NOW);
            spots.Apply(placement, 1, NOW + 10); // 2回届いても1つ

            Assert::AreEqual(size_t(1), spots.GetSpots().size());
            Assert::AreEqual(uint8_t(2), *spots.FindOwner(5));
        }

        TEST_METHOD(HitOnlyWhileActiveAndCloseAndOnce)
        {
            OilSpots spots;
            OilPlacement placement;
            placement.oilId = 9;
            placement.ownerId = 2;
            placement.pos = { 0.0f, 0.0f, 0.0f };
            placement.activeLocalMs = NOW;
            placement.expireLocalMs = NOW + OIL_LIFETIME_MS;
            spots.Apply(placement, 1, NOW - 300);

            Assert::IsFalse(spots.FindHit(0.0f, 0.0f, NOW - 1).has_value(), L"効き始める前は滑らない");
            Assert::IsFalse(spots.FindHit(OIL_HIT_DISTANCE + 1.0f, 0.0f, NOW + 10).has_value(), L"離れていれば滑らない");

            const std::optional<OilHit> hit = spots.FindHit(OIL_HIT_DISTANCE - 1.0f, 0.0f, NOW + 10);
            Assert::IsTrue(hit.has_value());
            Assert::AreEqual(uint16_t(9), *hit->oilId);
            Assert::IsFalse(spots.FindHit(0.0f, 0.0f, NOW + 20).has_value(), L"同じオイルで2回は滑らない");
        }

        TEST_METHOD(ExpiredOilIsRemoved)
        {
            OilSpots spots;
            spots.AddOwn(1, 1, { 0.0f, 0.0f, 0.0f }, NOW);
            spots.RemoveExpired(NOW + OIL_ARM_MS + OIL_LIFETIME_MS - 1);
            Assert::AreEqual(size_t(1), spots.GetSpots().size());
            spots.RemoveExpired(NOW + OIL_ARM_MS + OIL_LIFETIME_MS);
            Assert::AreEqual(size_t(0), spots.GetSpots().size());
        }
    };
}
