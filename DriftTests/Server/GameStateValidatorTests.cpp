/**
 * @file GameStateValidatorTests.cpp
 * @brief 座標の妥当性チェック（DriftGameServer/GameStateValidator）のテスト
 * @details
 * 不正を弾くだけでなく「普通のプレイヤーを誤って弾かない」ことも同じだけ大事。
 * 誤検知すると、その人の車が他の人の画面から消える。両方の向きを確かめる
 */
#include "Support/TestHelpers.h"
#include "Validation/GameStateValidator.h"

#include <limits>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;
using TestHelpers::MakeCarUpdate;
using TestHelpers::T0;

namespace GameStateValidatorTests
{
    constexpr uint8_t CLIENT = 3;
    constexpr uint64_t FRAME_MS = 16;

    /// @brief 普通の車の速さ（最高速 3450/秒 より少し遅い）
    constexpr float NORMAL_SPEED_PER_SEC = 3000.0f;

    TEST_CLASS(GameStateValidatorTests)
    {
    public:
        TEST_METHOD(AcceptsNormalDriving)
        {
            GameStateValidator validator;
            const float stepPerFrame = NORMAL_SPEED_PER_SEC * FRAME_MS / 1000.0f;

            for (int i = 0; i < 300; ++i)
            {
                const auto packet = MakeCarUpdate(CLIENT, stepPerFrame * i, 0.0f, NORMAL_SPEED_PER_SEC / 60.0f, 0.0f);
                Assert::IsTrue(validator.ValidateCarUpdate(packet, T0 + FRAME_MS * i), L"普通の走りを弾いてはいけない");
            }
        }

        TEST_METHOD(AcceptsPacketsArrivingInBurst)
        {
            // 回線が詰まった後は、数フレーム分がまとめて同じ時刻に届く。これを不正として扱うと誤検知になる
            GameStateValidator validator;
            Assert::IsTrue(validator.ValidateCarUpdate(MakeCarUpdate(CLIENT, 0.0f, 0.0f), T0));

            for (int i = 1; i <= 10; ++i)
            {
                Assert::IsTrue(validator.ValidateCarUpdate(MakeCarUpdate(CLIENT, 50.0f * i, 0.0f), T0 + 200));
            }
        }

        TEST_METHOD(RejectsTeleport)
        {
            GameStateValidator validator;
            Assert::IsTrue(validator.ValidateCarUpdate(MakeCarUpdate(CLIENT, 0.0f, 0.0f), T0));
            Assert::IsFalse(validator.ValidateCarUpdate(MakeCarUpdate(CLIENT, 30'000.0f, 0.0f), T0 + FRAME_MS));
        }

        TEST_METHOD(RejectsSustainedOverspeed)
        {
            // 1回の移動は小さくても、最高速の何倍もの速さで走り続ければ、貯めておいた余裕を使い切って弾かれる
            GameStateValidator validator;
            constexpr float CHEAT_SPEED_PER_SEC = 20'000.0f;
            const float stepPerFrame = CHEAT_SPEED_PER_SEC * FRAME_MS / 1000.0f;

            int rejected = 0;
            for (int i = 0; i < 120; ++i)
            {
                if (!validator.ValidateCarUpdate(MakeCarUpdate(CLIENT, stepPerFrame * i, 0.0f), T0 + FRAME_MS * i)) ++rejected;
            }
            Assert::IsTrue(rejected > 0);
        }

        TEST_METHOD(RejectsSpoofedVelocity)
        {
            // 位置が正しくても、速度を偽れば受け手の先読みで車を飛ばせる。最初の1件でも弾く
            GameStateValidator validator;
            Assert::IsFalse(validator.ValidateCarUpdate(MakeCarUpdate(CLIENT, 0.0f, 0.0f, 500.0f, 0.0f), T0));
        }

        TEST_METHOD(BrokenNumbersArriveAsWarpAndAreRejected)
        {
            // 量子化したので、NaN・無限大はパケットに乗らない（整数にする時に 0 になる）。
            // 遠くを走っている車なら 0 はワープになるので、移動量の判定で弾かれる
            GameStateValidator validator;
            const float nan = std::numeric_limits<float>::quiet_NaN();
            const float inf = std::numeric_limits<float>::infinity();

            Assert::IsTrue(validator.ValidateCarUpdate(MakeCarUpdate(CLIENT, 20'000.0f, 0.0f), T0));
            Assert::IsFalse(validator.ValidateCarUpdate(MakeCarUpdate(CLIENT, nan, 0.0f), T0 + FRAME_MS));
            Assert::IsFalse(validator.ValidateCarUpdate(MakeCarUpdate(CLIENT, inf, 0.0f), T0 + FRAME_MS * 2));

            // 弾いた値を基準として覚えていないので、元の場所の続きは受け付ける
            Assert::IsTrue(validator.ValidateCarUpdate(MakeCarUpdate(CLIENT, 20'000.0f, 0.0f), T0 + FRAME_MS * 3));
        }

        TEST_METHOD(ResyncsAfterLongRejectStreak)
        {
            // サーバーの基準の位置がずれたまま弾き続けると、その車は永久に他の人の画面から消える。
            // 30回続けて弾いたら、届いた位置を信じて合わせ直す
            GameStateValidator validator;
            Assert::IsTrue(validator.ValidateCarUpdate(MakeCarUpdate(CLIENT, 0.0f, 0.0f), T0));

            const auto farAway = MakeCarUpdate(CLIENT, 30'000.0f, 0.0f);
            for (int i = 1; i < 30; ++i)
            {
                Assert::IsFalse(validator.ValidateCarUpdate(farAway, T0 + FRAME_MS * i));
            }
            Assert::IsTrue(validator.ValidateCarUpdate(farAway, T0 + FRAME_MS * 30));
        }

        TEST_METHOD(ClientsAreJudgedSeparately)
        {
            GameStateValidator validator;
            Assert::IsTrue(validator.ValidateCarUpdate(MakeCarUpdate(1, 0.0f, 0.0f), T0));
            Assert::IsTrue(validator.ValidateCarUpdate(MakeCarUpdate(2, 30'000.0f, 0.0f), T0));
            Assert::IsFalse(validator.ValidateCarUpdate(MakeCarUpdate(1, 30'000.0f, 0.0f), T0 + FRAME_MS));
        }

        TEST_METHOD(ResetClientStartsFresh)
        {
            // 切断した人の ID は次の人が使う。前の人の位置で判定すると、入ってきた人を弾いてしまう
            GameStateValidator validator;
            Assert::IsTrue(validator.ValidateCarUpdate(MakeCarUpdate(CLIENT, 0.0f, 0.0f), T0));
            validator.ResetClient(CLIENT);
            Assert::IsTrue(validator.ValidateCarUpdate(MakeCarUpdate(CLIENT, 30'000.0f, 0.0f), T0 + FRAME_MS));
        }
    };
}
