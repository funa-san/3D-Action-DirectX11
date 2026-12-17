/**
 * @file OtherCarTouchTrackerTests.cpp
 * @brief 他車が動いた線分（OtherCarTouchTracker）のテスト：箱を取れる車だけ、通った道を出す
 */
#include <CppUnitTest.h>

#include "Game/Item/OtherCarTouchTracker.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace OtherCarTouchTrackerTests
{
    namespace
    {
        OtherCarSample At(uint8_t id, float x, float z, bool isBoosting = false, bool canTouch = true)
        {
            return OtherCarSample{ id, { x, z }, isBoosting, canTouch };
        }

        std::vector<OtherCarMove> Step(OtherCarTouchTracker& tracker, const std::vector<OtherCarSample>& cars)
        {
            std::vector<OtherCarMove> moves;
            tracker.Update(cars, moves);
            return moves;
        }
    }

    TEST_CLASS(OtherCarTouchTrackerTest)
    {
    public:
        TEST_METHOD(FirstFrameHasNoMoveAndNextFrameGivesTheSegment)
        {
            OtherCarTouchTracker tracker;
            Assert::AreEqual(size_t(0), Step(tracker, { At(2, 0, 0) }).size(), L"初めて見た車は前の位置が無い");

            const std::vector<OtherCarMove> moves = Step(tracker, { At(2, 50, 10) });
            Assert::AreEqual(size_t(1), moves.size());
            Assert::AreEqual(0.0f, moves[0].from.x);
            Assert::AreEqual(50.0f, moves[0].to.x);
            Assert::AreEqual(10.0f, moves[0].to.y);
        }

        TEST_METHOD(CarHoldingAnItemDoesNotTouchUntilItUsesIt)
        {
            OtherCarTouchTracker tracker;
            Step(tracker, { At(2, 0, 0) });
            tracker.OnItemWon(2);
            Assert::AreEqual(size_t(0), Step(tracker, { At(2, 50, 0) }).size(), L"持っている間は、その車の画面でも箱が消えない");

            tracker.OnItemUsed(2); // オイルを置いた
            Assert::AreEqual(size_t(1), Step(tracker, { At(2, 100, 0) }).size());
        }

        TEST_METHOD(StartingADashMeansTheItemWasUsed)
        {
            OtherCarTouchTracker tracker;
            Step(tracker, { At(2, 0, 0) });
            tracker.OnItemWon(2);
            Assert::AreEqual(size_t(1), Step(tracker, { At(2, 50, 0, true) }).size());
            Assert::IsFalse(tracker.IsHolding(2));
        }

        TEST_METHOD(TeleportAndFinishedCarsGiveNoSegment)
        {
            OtherCarTouchTracker tracker;
            Step(tracker, { At(2, 0, 0), At(3, 0, 0) });

            const std::vector<OtherCarMove> moves = Step(tracker, {
                At(2, OtherCarTouchTracker::MAX_MOVE_PER_FRAME + 1.0f, 0), // 新しい状態に瞬間移動した
                At(3, 50, 0, false, false) });                            // ゴールした
            Assert::AreEqual(size_t(0), moves.size());

            // 瞬間移動した先からは、また線分になる
            Assert::AreEqual(size_t(1), Step(tracker, { At(2, OtherCarTouchTracker::MAX_MOVE_PER_FRAME + 51.0f, 0) }).size());
        }

        TEST_METHOD(CarThatLeftIsForgotten)
        {
            OtherCarTouchTracker tracker;
            Step(tracker, { At(2, 0, 0) });
            tracker.OnItemWon(2);
            Step(tracker, {}); // 抜けた

            // 同じ ID で入り直した人は、前の人の位置や持ち物を引き継がない
            Assert::IsFalse(tracker.IsHolding(2));
            Assert::AreEqual(size_t(0), Step(tracker, { At(2, 500, 0) }).size());
        }
    };
}
