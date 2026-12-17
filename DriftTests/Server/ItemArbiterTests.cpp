/**
 * @file ItemArbiterTests.cpp
 * @brief アイテムの箱の取り合い（DriftGameServer/ItemArbiter）のテスト
 * @details
 * 一番確かめたいのは「回線の速い人が勝つのではなく、先に触った人が勝つ」こと。
 * 本物の回線では、請求が届く順番を狙って入れ替えるのは難しい。ここでは時刻を引数で渡せるので、その場面を確実に作れる
 */
#include "Support/TestHelpers.h"
#include "Item/ItemArbiter.h"

#include <memory>
#include <vector>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;
using TestHelpers::T0;

namespace ItemArbiterTests
{
    /// @brief 真ん中の列の、1つ目の場所の箱
    constexpr uint8_t BOX = 1;
    constexpr float BOX_LAP_POINT = ITEM_BOXES[BOX].lapPoint;

    /// @brief GO の時刻（テストの時計の起点と同じにしておく）
    constexpr uint64_t GO = T0;

    /// @brief 取り合いのテストの準備（GO 済みの判定役と、箱の近くを走っていた人たちの履歴）
    class ItemArbiterFixture
    {
    public:
        ItemArbiterFixture() : trail(std::make_unique<ProgressTrail>())
        {
            arbiter.Start(GO);
        }

        /**
         * @brief その人が GO から数秒、決まった進行度にいたことにする
         * @param clientId 走っていた人
         * @param progress 進行度
         */
        void StayAt(uint8_t clientId, float progress)
        {
            for (uint64_t t = GO; t <= GO + 6000; t += 50)
            {
                trail->Record(clientId, static_cast<uint32_t>(t), progress, t);
            }
        }

        /**
         * @brief 請求を1つ送る
         * @param clientId 請求した人
         * @param touchMs 触った時刻（サーバー時刻）
         * @param arrivedMs サーバーに届いた時刻
         */
        ItemClaimStatus Claim(uint8_t clientId, uint64_t touchMs, uint64_t arrivedMs, uint8_t boxId = BOX)
        {
            return arbiter.Claim(clientId, boxId, static_cast<uint32_t>(touchMs), *trail, arrivedMs);
        }

        /**
         * @brief その人の座標が、回線の遅れの分だけ遅れて届いたことにする
         * @param clientId 走っていた人
         * @param fromMs, toMs 座標を計算した時刻の範囲
         * @param progress 進行度
         * @param delayMs 計算してから届くまでの時間
         */
        void ArriveLate(uint8_t clientId, uint64_t fromMs, uint64_t toMs, float progress, uint64_t delayMs)
        {
            for (uint64_t t = fromMs; t <= toMs; t += 50)
            {
                trail->Record(clientId, static_cast<uint32_t>(t), progress, t + delayMs);
            }
        }

        /// @brief 時刻を進め、その間に決まった結果を返す（座標を待っていた請求の判定は deferred に入る）
        std::vector<ItemDecision> Advance(uint64_t nowMs)
        {
            std::vector<ItemDecision> decisions;
            arbiter.Update(nowMs, *trail, decisions, deferred);
            return decisions;
        }

        ItemArbiter arbiter;
        std::unique_ptr<ProgressTrail> trail; ///< 256人分あるので大きい。ヒープに置く
        std::vector<ItemDeferredClaim> deferred; ///< これまでに判定した、座標を待っていた請求
    };

    TEST_CLASS(ItemArbiterTests)
    {
    public:
        TEST_METHOD(EarlierTouchWinsEvenIfClaimArrivesLater)
        {
            // 1 は回線が速く、先に請求が届く。2 は 10ms 先に触っていたが、回線が遅く後から届く
            ItemArbiterFixture f;
            f.StayAt(1, BOX_LAP_POINT);
            f.StayAt(2, BOX_LAP_POINT);

            Assert::AreEqual(ItemClaimStatus::Accepted, f.Claim(1, GO + 1000, GO + 1050));
            Assert::AreEqual(ItemClaimStatus::Accepted, f.Claim(2, GO + 990, GO + 1080));

            // 窓が閉じる前は決めない
            Assert::AreEqual(size_t{ 0 }, f.Advance(GO + 1050 + ITEM_DECISION_WINDOW_MS - 1).size());

            const std::vector<ItemDecision> decisions = f.Advance(GO + 1050 + ITEM_DECISION_WINDOW_MS);
            Assert::AreEqual(size_t{ 1 }, decisions.size());
            Assert::AreEqual(2, static_cast<int>(decisions[0].winnerId));
            Assert::AreEqual(1, static_cast<int>(decisions[0].firstArrivedId));
            Assert::AreEqual(1, f.arbiter.GetStats().reordered);
            Assert::AreEqual(1, f.arbiter.GetStats().contested);
        }

        TEST_METHOD(TieGoesToLowerIdOnEveryMachine)
        {
            // 同じ時刻に触ったら ID の小さい方。順位と同じ決まりにして、どの端末から見ても同じ結果にする
            ItemArbiterFixture f;
            f.StayAt(2, BOX_LAP_POINT);
            f.StayAt(3, BOX_LAP_POINT);

            f.Claim(3, GO + 1000, GO + 1010);
            f.Claim(2, GO + 1000, GO + 1020);

            const std::vector<ItemDecision> decisions = f.Advance(GO + 2000);
            Assert::AreEqual(2, static_cast<int>(decisions.at(0).winnerId));
        }

        TEST_METHOD(ClaimAfterWindowIsTooLate)
        {
            ItemArbiterFixture f;
            for (uint8_t id = 1; id <= 3; ++id) f.StayAt(id, BOX_LAP_POINT);

            f.Claim(1, GO + 1000, GO + 1010);
            f.Advance(GO + 1010 + ITEM_DECISION_WINDOW_MS);

            // 勝った人より先に触っていたのに窓に間に合わなかった。増えてきたら窓を延ばす目安になるので数える
            Assert::AreEqual(ItemClaimStatus::TooLate, f.Claim(2, GO + 995, GO + 1200));
            Assert::AreEqual(1, f.arbiter.GetStats().tooLate);

            // 勝った人より後に触ったなら、ただの取られた後
            Assert::AreEqual(ItemClaimStatus::AlreadyTaken, f.Claim(3, GO + 1050, GO + 1210));
        }

        TEST_METHOD(RejectsClaimFromCarThatWasNotNearBox)
        {
            // 箱に着いてから「少し前に触った」と嘘をついても、その時刻の座標が箱から遠ければ受け付けない
            ItemArbiterFixture f;
            f.StayAt(1, BOX_LAP_POINT + ITEM_PROGRESS_TOLERANCE * 2.0f);

            Assert::AreEqual(ItemClaimStatus::TooFar, f.Claim(1, GO + 1000, GO + 1010));
            Assert::AreEqual(1, f.arbiter.GetStats().tooFar);
        }

        TEST_METHOD(RejectsClaimWhosePositionNeverArrives)
        {
            // 座標が来るのを待つが、待つ上限を過ぎても来なければ、確かめようがないので断る
            ItemArbiterFixture f;
            Assert::AreEqual(ItemClaimStatus::Pending, f.Claim(9, GO + 1000, GO + 1010));

            f.Advance(GO + 1010 + ItemArbiter::POSITION_WAIT_MS - 1);
            Assert::AreEqual(size_t{ 0 }, f.deferred.size());

            f.Advance(GO + 1010 + ItemArbiter::POSITION_WAIT_MS);
            Assert::AreEqual(size_t{ 1 }, f.deferred.size());
            Assert::AreEqual(ItemClaimStatus::NoTrail, f.deferred[0].status);
        }

        TEST_METHOD(WaitsForPositionThatArrivesAfterClaim)
        {
            // 請求は TCP、座標は UDP。座標が 150ms 遅れて届く回線では、触った時刻の座標より先に請求が届く。
            // その時点の最新の座標（150ms 前の位置）で判定すると、箱の手前にいたことになって断ってしまう
            ItemArbiterFixture f;
            const float approaching = BOX_LAP_POINT - ITEM_PROGRESS_TOLERANCE * 2.0f;
            f.ArriveLate(1, GO, GO + 950, approaching, 150);

            Assert::AreEqual(ItemClaimStatus::Pending, f.Claim(1, GO + 1000, GO + 1005));
            Assert::AreEqual(1, f.arbiter.GetStats().waited);

            // 触った時刻の座標が届いたら、その座標で判定する
            f.ArriveLate(1, GO + 1000, GO + 1100, BOX_LAP_POINT, 150);
            f.Advance(GO + 1150);
            Assert::AreEqual(size_t{ 1 }, f.deferred.size());
            Assert::AreEqual(ItemClaimStatus::Accepted, f.deferred[0].status);

            const std::vector<ItemDecision> decisions = f.Advance(GO + 1150 + ITEM_DECISION_WINDOW_MS);
            Assert::AreEqual(1, static_cast<int>(decisions.at(0).winnerId));
            Assert::AreEqual(0, f.arbiter.GetStats().tooFar);
        }

        TEST_METHOD(EarlierToucherWithDelayedPositionStillWins)
        {
            // bot で見つけた場面：1 が先に触ったが座標が遅れていて、2 の請求だけが先に窓に入る。
            // 窓が閉じても 1 の座標を待っている間は決めず、届いてから「先に触った 1」を勝ちにする
            ItemArbiterFixture f;
            f.ArriveLate(1, GO, GO + 950, BOX_LAP_POINT, 150);
            f.StayAt(2, BOX_LAP_POINT);

            Assert::AreEqual(ItemClaimStatus::Pending, f.Claim(1, GO + 1000, GO + 1005));
            Assert::AreEqual(ItemClaimStatus::Accepted, f.Claim(2, GO + 1020, GO + 1025));

            // 2 の窓が閉じる時刻になっても、1 を待っているので決めない
            Assert::AreEqual(size_t{ 0 }, f.Advance(GO + 1025 + ITEM_DECISION_WINDOW_MS).size());

            f.ArriveLate(1, GO + 1000, GO + 1100, BOX_LAP_POINT, 150);
            const std::vector<ItemDecision> decisions = f.Advance(GO + 1160);

            Assert::AreEqual(size_t{ 1 }, decisions.size());
            Assert::AreEqual(1, static_cast<int>(decisions[0].winnerId));
            Assert::AreEqual(2, static_cast<int>(decisions[0].firstArrivedId));
        }

        TEST_METHOD(DoesNotWaitForeverForOtherPlayersPosition)
        {
            // 座標が届かない人がいても、待つ上限を過ぎれば、ほかの人の取り合いは決まる
            ItemArbiterFixture f;
            f.StayAt(2, BOX_LAP_POINT);

            Assert::AreEqual(ItemClaimStatus::Pending, f.Claim(9, GO + 1000, GO + 1005));
            Assert::AreEqual(ItemClaimStatus::Accepted, f.Claim(2, GO + 1020, GO + 1025));

            const std::vector<ItemDecision> decisions = f.Advance(GO + 1005 + ItemArbiter::POSITION_WAIT_MS);
            Assert::AreEqual(2, static_cast<int>(decisions.at(0).winnerId));
        }

        TEST_METHOD(IgnoresDuplicateClaimWhileWaiting)
        {
            ItemArbiterFixture f;
            Assert::AreEqual(ItemClaimStatus::Pending, f.Claim(9, GO + 1000, GO + 1005));
            Assert::AreEqual(ItemClaimStatus::Duplicate, f.Claim(9, GO + 1001, GO + 1010));
        }

        TEST_METHOD(StopDropsWaitingClaims)
        {
            ItemArbiterFixture f;
            f.Claim(9, GO + 1000, GO + 1005);
            f.arbiter.Stop();

            f.Advance(GO + 5000);
            Assert::AreEqual(size_t{ 0 }, f.deferred.size());
        }

        TEST_METHOD(RejectsClaimBeforeRaceOrForUnknownBox)
        {
            ItemArbiterFixture f;
            f.StayAt(1, BOX_LAP_POINT);

            Assert::AreEqual(ItemClaimStatus::NotStarted, f.Claim(1, GO - 10, GO - 5));
            Assert::AreEqual(ItemClaimStatus::UnknownBox, f.Claim(1, GO + 1000, GO + 1010, ITEM_BOX_COUNT));

            f.arbiter.Stop();
            Assert::AreEqual(ItemClaimStatus::NotStarted, f.Claim(1, GO + 1000, GO + 1010));
        }

        TEST_METHOD(ClampsTouchTimeIntoPlausibleRange)
        {
            // 未来の時刻を申告しても、届いた時刻より後に触ったことにはならない
            ItemArbiterFixture f;
            f.StayAt(1, BOX_LAP_POINT);

            f.Claim(1, GO + 1500, GO + 1000);
            const std::vector<ItemDecision> decisions = f.Advance(GO + 2000);

            Assert::AreEqual(GO + 1000, decisions.at(0).winnerTouchMs);
            Assert::AreEqual(1, f.arbiter.GetStats().clamped);
        }

        TEST_METHOD(IgnoresDuplicateClaim)
        {
            ItemArbiterFixture f;
            f.StayAt(1, BOX_LAP_POINT);

            Assert::AreEqual(ItemClaimStatus::Accepted, f.Claim(1, GO + 1000, GO + 1010));
            Assert::AreEqual(ItemClaimStatus::Duplicate, f.Claim(1, GO + 1001, GO + 1020));
        }

        TEST_METHOD(BoxRespawnsAtAnnouncedTime)
        {
            // 戻る時刻は「勝った人が触った時刻 + 3秒」。全員の画面で同じ時刻に戻る
            ItemArbiterFixture f;
            f.StayAt(1, BOX_LAP_POINT);
            f.StayAt(2, BOX_LAP_POINT);

            f.Claim(1, GO + 1000, GO + 1010);
            const std::vector<ItemDecision> decisions = f.Advance(GO + 1200);
            const uint64_t respawnMs = decisions.at(0).respawnMs;
            Assert::AreEqual(GO + 1000 + ITEM_RESPAWN_MS, respawnMs);

            Assert::AreEqual(ItemClaimStatus::AlreadyTaken, f.Claim(2, respawnMs - 100, respawnMs - 50));
            Assert::AreEqual(ItemClaimStatus::Accepted, f.Claim(2, respawnMs + 100, respawnMs + 150));
        }

        TEST_METHOD(StartResetsBoxesForNextRace)
        {
            ItemArbiterFixture f;
            f.StayAt(1, BOX_LAP_POINT);
            f.Claim(1, GO + 1000, GO + 1010);
            f.Advance(GO + 1200);

            f.arbiter.Start(GO);
            Assert::AreEqual(0, f.arbiter.GetStats().decided);
            Assert::AreEqual(ItemClaimStatus::Accepted, f.Claim(1, GO + 1300, GO + 1310));
        }
    };
}
