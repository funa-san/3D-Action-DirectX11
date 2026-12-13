/**
 * @file CarMotionVerifierTests.cpp
 * @brief サーバーの車の動きの計算し直し（DriftGameServer/CarMotionVerifier）のテスト
 * @details
 * 送り手の決まり（30Hz に加えて、操作が 0.25 以上変わったらすぐ送り、次のステップでもう1回送る）を
 * 小さく真似た「送り手」で車を走らせ、正直に走った時のずれと、性能を改ざんした時のずれを比べる。
 * 正直な人を疑わないことと、改ざんを見つけることの、両方の向きを確かめる
 */
#include <CppUnitTest.h>

#include "CarMotionVerifier.h"
#include "Domain/Car/CarPhysics.h"

#include <cmath>
#include <filesystem>
#include <functional>
#include <vector>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace CarMotionVerifierTests
{
    constexpr uint8_t CLIENT = 2;
    constexpr uint8_t OTHER = 5;
    constexpr uint32_t START_MS = 100000;

    using Outcome = CarMotionVerifier::Outcome;
    using InputAt = std::function<CarInputState(int step)>;

    /// @brief ステップ番号の時刻（クライアントの固定 60Hz と同じく、ms に丸める）
    uint32_t TimeOfStep(int step)
    {
        return START_MS + static_cast<uint32_t>(std::lround(step * 1000.0 / 60.0));
    }

    /// @brief 車の状態と操作を、送るパケットにする
    PacketCarUpdate MakePacket(uint8_t id, uint32_t sequence, int step, const CarPhysicsState& state, const CarInputState& input)
    {
        PacketCarUpdate packet = {};
        packet.header = MakeHeader<PacketCarUpdate>(PacketType::CarUpdate, id);
        packet.sequence = sequence;
        packet.sendTimeMs = TimeOfStep(step);

        CarStateValues values;
        values.posX = state.posX;
        values.posZ = state.posZ;
        values.rotY = state.yawDeg;
        values.velX = state.velX;
        values.velZ = state.velZ;
        packet.state = QuantizeCarState(values);

        packet.accelInput = EncodeInputAxis(input.accel);
        packet.turnInput = EncodeInputAxis(input.turn);
        packet.flags.isHandbrake = input.handbrake ? 1 : 0;
        packet.flags.isBoosting = input.boost ? 1 : 0;
        packet.flags.isSpinning = input.spin ? 1 : 0;
        packet.flags.isOnRoad = 1;
        return packet;
    }

    /**
     * @brief 送り手を真似て車を走らせ、送ったパケットを返す
     * @param clientParams 送り手の車の性能（改ざんした値も渡せる）
     * @param inputAt ステップごとの操作
     * @param steps 走らせるステップ数
     * @param stepsPerDecision 何ステップごとに送るかを決めるか。1 ならステップごと（今の作り）。
     *        2 は、以前の「1フレームで2ステップ進めてから、最後の状態だけで決める」作りを真似る
     */
    std::vector<PacketCarUpdate> Drive(const CarPhysicsParams& clientParams, const InputAt& inputAt, int steps,
        uint8_t id = CLIENT, CarPhysicsState state = {}, int stepsPerDecision = 1)
    {
        std::vector<PacketCarUpdate> sent;
        CarInputState lastSent;
        int lastSentStep = -1000;
        bool pendingResend = false;
        uint32_t sequence = 1;

        for (int step = 1; step <= steps; ++step)
        {
            const CarInputState input = inputAt(step);
            state = CarPhysicsCore::Step(clientParams, state, input, true, CarMotionVerifier::STEP_SEC);
            if (step % stepsPerDecision != 0) continue;

            const bool changed = input.handbrake != lastSent.handbrake || input.boost != lastSent.boost
                || input.spin != lastSent.spin
                || std::abs(input.accel - lastSent.accel) >= 0.25f || std::abs(input.turn - lastSent.turn) >= 0.25f;
            const bool interval = step - lastSentStep >= 2; // 30Hz

            if (changed || pendingResend || interval)
            {
                pendingResend = changed;
                sent.push_back(MakePacket(id, sequence++, step, state, input));
                lastSent = input;
                lastSentStep = step;
            }
        }
        return sent;
    }

    /// @brief 集計の数字を、失敗した時に読めるようにテストのログへ出す
    void LogSummary(const wchar_t* label, const CarMotionVerifier::Summary& summary)
    {
        const std::wstring text = std::wstring(label)
            + L": compared " + std::to_wstring(summary.counts[static_cast<size_t>(Outcome::Compared)])
            + L" p50 " + std::to_wstring(summary.positionP50)
            + L" p95 " + std::to_wstring(summary.positionP95)
            + L" max " + std::to_wstring(summary.positionMax)
            + L" | yaw p50 " + std::to_wstring(summary.yawP50)
            + L" p95 " + std::to_wstring(summary.yawP95)
            + L" max " + std::to_wstring(summary.yawMax);
        Logger::WriteMessage(text.c_str());
    }

    /// @brief 全部を計算し直して、集計を返す
    CarMotionVerifier::Summary Verify(const std::vector<PacketCarUpdate>& packets)
    {
        CarMotionVerifier verifier;
        const uint8_t mates[] = { CLIENT };
        for (const PacketCarUpdate& packet : packets) verifier.Observe(packet, mates, &OFFICIAL_CAR_PARAMS);
        return verifier.Summarize(CLIENT);
    }

    /// @brief 長く走らせる時の、走り出す位置
    /// @details 位置は 16bit（目盛り 1）で送るので ±32767 の外は端に寄る。前（-Z）へ8秒走っても範囲に収まるよう、+Z 側から出る
    CarPhysicsState LongRunStart()
    {
        CarPhysicsState state;
        state.posZ = 20000.0f;
        return state;
    }

    constexpr int LONG_RUN_STEPS = 60 * 8; ///< 長く走らせるステップ数（8秒）

    /// @brief 正直な走り：アクセル全開で、2秒周期で左右に切り、時々サイドブレーキでドリフトする
    CarInputState Weaving(int step)
    {
        CarInputState input;
        input.accel = 1.0f;
        input.turn = std::sin(step * 2.0f * 3.14159f / 120.0f);
        input.handbrake = (step / 90) % 3 == 1;
        return input;
    }

    TEST_CLASS(HonestDrivingTests)
    {
    public:
        // 正直に走った時のずれは、量子化（位置の目盛り 1・速度の目盛り 1/32）と、間の小さな操作の変化だけ
        TEST_METHOD(HonestGapStaysSmall)
        {
            const auto summary = Verify(Drive(OFFICIAL_CAR_PARAMS, Weaving, LONG_RUN_STEPS, CLIENT, LongRunStart()));
            LogSummary(L"honest", summary);

            Assert::IsTrue(summary.counts[static_cast<size_t>(Outcome::Compared)] > 200, L"ほとんどを比べている");
            Assert::IsTrue(summary.positionMax < 3.0f, L"正直な走りの位置のずれは小さい");
            Assert::IsTrue(summary.yawMax < 0.5f, L"正直な走りの向きのずれは小さい");
        }

        TEST_METHOD(SpinAndBoostAreSimulatedToo)
        {
            const InputAt input = [](int step)
                {
                    CarInputState in{ .accel = 1.0f, .turn = 0.3f };
                    in.boost = step > 60 && step < 150;
                    in.spin = step > 200 && step < 260;
                    return in;
                };
            Assert::IsTrue(Verify(Drive(OFFICIAL_CAR_PARAMS, input, 400)).positionMax < 3.0f);
        }
    };

    // 本物のゲームの計測で、スピンした bot に向きのずれ 11.28 度（スピン 1ステップぶんの 12 度）が出た。
    // 原因は、送るかどうかをフレームの最後の状態だけで決めていたこと。1フレームで2ステップ進むと、
    // 1ステップ目で変わった操作を送らずに飛ばすので、サーバー（と他車の先読み）は1ステップぶん古い操作で計算してしまう
    TEST_CLASS(SendDecisionTimingTests)
    {
    public:
        /// @brief 奇数ステップでスピンが始まり、奇数ステップで終わる走り（2ステップずつ決めると、変わった瞬間を飛ばす）
        static CarInputState SpinOnOddStep(int step)
        {
            CarInputState input{ .accel = 1.0f, .turn = 0.2f };
            input.spin = step >= 61 && step < 121;
            return input;
        }

        TEST_METHOD(DecidingOncePerTwoStepsMissesTheSpinStart)
        {
            const auto summary = Verify(Drive(OFFICIAL_CAR_PARAMS, SpinOnOddStep, 200, CLIENT, {}, 2));
            LogSummary(L"decide every 2 steps", summary);
            Assert::IsTrue(summary.yawMax > 10.0f, L"スピンの始まりか終わりで、1ステップぶん（12度）ずれる");
        }

        TEST_METHOD(DecidingEveryStepKeepsTheGapSmall)
        {
            const auto summary = Verify(Drive(OFFICIAL_CAR_PARAMS, SpinOnOddStep, 200, CLIENT, {}, 1));
            LogSummary(L"decide every step", summary);
            Assert::IsTrue(summary.yawMax < 0.5f);
            Assert::IsTrue(summary.positionMax < 3.0f);
        }
    };

    TEST_CLASS(TamperingTests)
    {
    public:
        // 今の検証（最高速の3倍まで）では通る改ざん。計算し直すと、正直な走りよりずっと大きくずれる
        TEST_METHOD(TopSpeedTimes1_2IsFarFromHonest)
        {
            CarPhysicsParams cheat = OFFICIAL_CAR_PARAMS;
            cheat.maxSpeed *= 1.2f;
            cheat.acceleration *= 1.2f;

            const auto honest = Verify(Drive(OFFICIAL_CAR_PARAMS, Weaving, LONG_RUN_STEPS, CLIENT, LongRunStart()));
            const auto tampered = Verify(Drive(cheat, Weaving, LONG_RUN_STEPS, CLIENT, LongRunStart()));
            LogSummary(L"honest", honest);
            LogSummary(L"top speed x1.2", tampered);

            Assert::IsTrue(tampered.positionP95 > honest.positionMax * 3.0f);
        }

        TEST_METHOD(TurnSpeedTimes2IsFarFromHonest)
        {
            CarPhysicsParams cheat = OFFICIAL_CAR_PARAMS;
            cheat.turnSpeed *= 2.0f;

            const auto honest = Verify(Drive(OFFICIAL_CAR_PARAMS, Weaving, LONG_RUN_STEPS, CLIENT, LongRunStart()));
            const auto tampered = Verify(Drive(cheat, Weaving, LONG_RUN_STEPS, CLIENT, LongRunStart()));
            LogSummary(L"honest", honest);
            LogSummary(L"turn x2", tampered);

            // パケットの間（2ステップほど）では位置はあまりずれない。曲がる速さの改ざんは向きに出る
            Assert::IsTrue(tampered.yawP95 > honest.yawMax * 2.0f);
        }
    };

    TEST_CLASS(SkipTests)
    {
    public:
        TEST_METHOD(FirstPacketOnlyBecomesTheAnchor)
        {
            CarMotionVerifier verifier;
            const uint8_t mates[] = { CLIENT };
            const auto result = verifier.Observe(MakePacket(CLIENT, 1, 1, {}, {}), mates, &OFFICIAL_CAR_PARAMS);
            Assert::IsTrue(result.outcome == Outcome::FirstSample);
        }

        TEST_METHOD(OlderPacketIsIgnored)
        {
            const auto packets = Drive(OFFICIAL_CAR_PARAMS, Weaving, 30);
            CarMotionVerifier verifier;
            const uint8_t mates[] = { CLIENT };
            verifier.Observe(packets[0], mates, &OFFICIAL_CAR_PARAMS);
            verifier.Observe(packets[2], mates, &OFFICIAL_CAR_PARAMS);

            Assert::IsTrue(verifier.Observe(packets[1], mates, &OFFICIAL_CAR_PARAMS).outcome == Outcome::OutOfOrder);
            Assert::IsTrue(verifier.Observe(packets[3], mates, &OFFICIAL_CAR_PARAMS).outcome == Outcome::Compared,
                L"入れ替わった古いものは起点にしないので、次は普通に比べられる");
        }

        TEST_METHOD(LongGapIsNotComparedButReanchors)
        {
            const auto packets = Drive(OFFICIAL_CAR_PARAMS, Weaving, 120);
            CarMotionVerifier verifier;
            const uint8_t mates[] = { CLIENT };
            verifier.Observe(packets[0], mates, &OFFICIAL_CAR_PARAMS);

            // 間のパケットがまとめて落ちた
            const auto gap = verifier.Observe(packets[20], mates, &OFFICIAL_CAR_PARAMS);
            Assert::IsTrue(gap.outcome == Outcome::Gap);
            Assert::IsTrue(gap.steps > CarMotionVerifier::MAX_COMPARE_STEPS);

            const auto next = verifier.Observe(packets[21], mates, &OFFICIAL_CAR_PARAMS);
            Assert::IsTrue(next.outcome == Outcome::Compared);
            Assert::IsTrue(next.positionGap < 3.0f);
        }

        TEST_METHOD(NearOtherCarIsNotCompared)
        {
            CarMotionVerifier verifier;
            const uint8_t mates[] = { CLIENT, OTHER };

            const auto mine = Drive(OFFICIAL_CAR_PARAMS, Weaving, 30);
            CarPhysicsState beside;
            beside.posX = 300.0f; // 車1台ぶん横
            const auto other = Drive(OFFICIAL_CAR_PARAMS, [](int) { return CarInputState{}; }, 30, OTHER, beside);

            verifier.Observe(other[0], mates, &OFFICIAL_CAR_PARAMS);
            verifier.Observe(mine[0], mates, &OFFICIAL_CAR_PARAMS);
            Assert::IsTrue(verifier.Observe(mine[1], mates, &OFFICIAL_CAR_PARAMS).outcome == Outcome::NearOtherCar);
        }

        // 並んで走る車（ぶつからない距離）は比べ続ける。他車の位置は時刻をそろえてから比べる
        TEST_METHOD(SideBySideCarIsStillCompared)
        {
            CarMotionVerifier verifier;
            const uint8_t mates[] = { CLIENT, OTHER };
            const InputAt gas = [](int) { return CarInputState{ .accel = 1.0f }; };

            // 横に 800 離れて、同じように走る車（以前の 1200 では、ずっと比べられなかった距離）
            CarPhysicsState mineStart = LongRunStart();
            CarPhysicsState otherStart = LongRunStart();
            otherStart.posX = 800.0f;
            const auto mine = Drive(OFFICIAL_CAR_PARAMS, gas, 120, CLIENT, mineStart);
            const auto other = Drive(OFFICIAL_CAR_PARAMS, gas, 121, OTHER, otherStart);

            int compared = 0;
            for (size_t i = 0; i < mine.size(); ++i)
            {
                if (i < other.size()) verifier.Observe(other[i], mates, &OFFICIAL_CAR_PARAMS);
                if (verifier.Observe(mine[i], mates, &OFFICIAL_CAR_PARAMS).outcome == Outcome::Compared) ++compared;
            }
            Assert::IsTrue(compared > static_cast<int>(mine.size()) - 3);
        }

        TEST_METHOD(FarOtherCarDoesNotStopComparing)
        {
            CarMotionVerifier verifier;
            const uint8_t mates[] = { CLIENT, OTHER };

            const auto mine = Drive(OFFICIAL_CAR_PARAMS, Weaving, 30);
            CarPhysicsState far;
            far.posX = 5000.0f;
            const auto other = Drive(OFFICIAL_CAR_PARAMS, [](int) { return CarInputState{}; }, 30, OTHER, far);

            verifier.Observe(other[0], mates, &OFFICIAL_CAR_PARAMS);
            verifier.Observe(mine[0], mates, &OFFICIAL_CAR_PARAMS);
            Assert::IsTrue(verifier.Observe(mine[1], mates, &OFFICIAL_CAR_PARAMS).outcome == Outcome::Compared);
        }

        TEST_METHOD(UnknownParamsAreNotCompared)
        {
            const auto packets = Drive(OFFICIAL_CAR_PARAMS, Weaving, 30);
            CarMotionVerifier verifier;
            const uint8_t mates[] = { CLIENT };
            verifier.Observe(packets[0], mates, nullptr);
            Assert::IsTrue(verifier.Observe(packets[1], mates, nullptr).outcome == Outcome::UnknownParams);
        }

        TEST_METHOD(ResetForgetsTheAnchorAndCounts)
        {
            const auto packets = Drive(OFFICIAL_CAR_PARAMS, Weaving, 30);
            CarMotionVerifier verifier;
            const uint8_t mates[] = { CLIENT };
            verifier.Observe(packets[0], mates, &OFFICIAL_CAR_PARAMS);
            verifier.Observe(packets[1], mates, &OFFICIAL_CAR_PARAMS);

            verifier.ResetClient(CLIENT);
            Assert::AreEqual(0, verifier.Summarize(CLIENT).counts[static_cast<size_t>(Outcome::Compared)]);
            Assert::IsTrue(verifier.Observe(packets[2], mates, &OFFICIAL_CAR_PARAMS).outcome == Outcome::FirstSample,
                L"次のレースのスタート地点を、前のレースの続きとして比べない");
        }
    };

    TEST_CLASS(OfficialParamsTests)
    {
    public:
        // サーバーは JSON を読まず、Shared の公式の値で計算し直す。car_physics.json を調整したのに直し忘れると、ここで落ちる
        TEST_METHOD(CarTuningMatchesJson)
        {
            // __FILE__ は UTF-8（/utf-8 でビルドしている）なので、日本語のフォルダー名でも壊れないワイド文字の __FILEW__ を使う
            const std::filesystem::path json =
                std::filesystem::path(__FILEW__).parent_path() / ".." / "DirectX113D" / "Asset" / "Config" / "car_physics.json";

            CarPhysicsParams loaded;
            Assert::IsTrue(CarPhysics::LoadParams(json.string(), loaded), L"car_physics.json を読めること");
            Assert::AreEqual(CarPhysics::HashParams(loaded), CarPhysicsCore::HashParams(OFFICIAL_CAR_PARAMS),
                L"Shared/CarPhysicsCore.h の OFFICIAL_CAR_PARAMS を car_physics.json に合わせる");
        }
    };
}
