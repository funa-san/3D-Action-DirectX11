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

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <functional>
#include <random>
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
    using ParamsAt = std::function<CarPhysicsParams(int step)>;

    std::vector<PacketCarUpdate> DriveWith(const ParamsAt& paramsAt, const InputAt& inputAt, int steps,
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
            state = CarPhysicsCore::Step(paramsAt(step), state, input, true, CarMotionVerifier::STEP_SEC);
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

    std::vector<PacketCarUpdate> Drive(const CarPhysicsParams& clientParams, const InputAt& inputAt, int steps,
        uint8_t id = CLIENT, CarPhysicsState state = {}, int stepsPerDecision = 1)
    {
        return DriveWith([&clientParams](int) { return clientParams; }, inputAt, steps, id, state, stepsPerDecision);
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

    // ---- 疑う判定（第3段階） ----

    /// @brief 悪い回線を真似る：一定の割合で落とし、たまに隣どうしを入れ替える（同じ種なら毎回同じ）
    std::vector<PacketCarUpdate> BadLink(const std::vector<PacketCarUpdate>& sent, float lossRatio, uint32_t seed)
    {
        std::mt19937 random(seed);
        std::uniform_real_distribution<float> unit(0.0f, 1.0f);
        std::vector<PacketCarUpdate> arrived;
        for (const PacketCarUpdate& packet : sent)
        {
            if (unit(random) < lossRatio) continue;
            arrived.push_back(packet);
            if (arrived.size() >= 2 && unit(random) < 0.02f) std::swap(arrived[arrived.size() - 1], arrived[arrived.size() - 2]);
        }
        return arrived;
    }

    /// @brief bot のずると同じ書き換え（DirectX113D/Game/Bot/LocalBot.cpp の ApplyBotCheat）
    CarPhysicsParams TopSpeedCheat() { auto p = OFFICIAL_CAR_PARAMS; p.maxSpeed *= 1.2f; p.acceleration *= 1.2f; return p; }
    CarPhysicsParams AccelerationCheat() { auto p = OFFICIAL_CAR_PARAMS; p.acceleration *= 2.0f; return p; }
    CarPhysicsParams TurnSpeedCheat() { auto p = OFFICIAL_CAR_PARAMS; p.turnSpeed *= 2.0f; return p; }

    /// @brief 届いた順に計算し直して、初めて疑った時刻（最初の1件から。疑わなかったら -1）を返す
    int32_t FirstSuspectedMs(const std::vector<PacketCarUpdate>& packets, CarMotionVerifier& verifier)
    {
        const uint8_t mates[] = { CLIENT };
        for (const PacketCarUpdate& packet : packets)
        {
            if (verifier.Observe(packet, mates, &OFFICIAL_CAR_PARAMS).isSuspected)
            {
                return static_cast<int32_t>(packet.sendTimeMs - packets.front().sendTimeMs);
            }
        }
        return -1;
    }

    TEST_CLASS(JudgementTests)
    {
    public:
        // 正直な走りを、悪い回線（ロス 10%・たまに入れ替わる）で 8秒 × 20回（2分40秒）。一度も疑わない
        TEST_METHOD(HonestDriverOnBadLinkIsNeverSuspected)
        {
            float worst = 0.0f;
            int large = 0;
            int compared = 0;
            for (uint32_t run = 0; run < 20; ++run)
            {
                // 走り方も毎回少し変える（左右に切る周期とドリフトの位置）
                const InputAt input = [run](int step)
                    {
                        CarInputState in;
                        in.accel = 1.0f;
                        in.turn = std::sin(step * 2.0f * 3.14159f / (90.0f + 10.0f * run));
                        in.handbrake = ((step + 37 * static_cast<int>(run)) / 80) % 3 == 1;
                        return in;
                    };
                CarMotionVerifier verifier;
                const auto packets = BadLink(Drive(OFFICIAL_CAR_PARAMS, input, LONG_RUN_STEPS, CLIENT, LongRunStart()), 0.10f, 100 + run);
                Assert::AreEqual(-1, FirstSuspectedMs(packets, verifier), L"正直な走りは疑わない");

                const auto summary = verifier.Summarize(CLIENT);
                worst = (std::max)(worst, summary.suspicionMax);
                large += summary.largeGaps;
                compared += summary.counts[static_cast<size_t>(Outcome::Compared)];
            }
            Logger::WriteMessage((L"honest x20 on 10% loss: compared " + std::to_wstring(compared)
                + L" large " + std::to_wstring(large) + L" suspicion max " + std::to_wstring(worst)).c_str());
            Assert::IsTrue(worst < CarMotionVerifier::SUSPICION_LIMIT / 2.0f, L"疑う線まで、半分以上の余裕がある");
        }

        // ずるは3つとも、悪い回線でも、止まった状態から走り出して数秒以内に見つける
        // （最高速 x1.2 は、本当の最高速に届くまでは、ずれが小さい。届いてから 1〜2秒で見つける）
        TEST_METHOD(EveryCheatIsFoundWithinSecondsEvenOnBadLink)
        {
            const struct { const wchar_t* name; CarPhysicsParams params; } cheats[] = {
                { L"top speed x1.2", TopSpeedCheat() },
                { L"acceleration x2", AccelerationCheat() },
                { L"turn speed x2", TurnSpeedCheat() },
            };
            bool allFound = true;
            for (const auto& cheat : cheats)
            {
                for (const float loss : { 0.0f, 0.10f })
                {
                    CarMotionVerifier verifier;
                    const auto packets = BadLink(Drive(cheat.params, Weaving, LONG_RUN_STEPS, CLIENT, LongRunStart()), loss, 7);
                    const int32_t foundMs = FirstSuspectedMs(packets, verifier);
                    const auto summary = verifier.Summarize(CLIENT);
                    Logger::WriteMessage((std::wstring(cheat.name) + L" loss " + std::to_wstring(static_cast<int>(loss * 100))
                        + L"%: found after " + std::to_wstring(foundMs) + L" ms, large " + std::to_wstring(summary.largeGaps)
                        + L" / compared " + std::to_wstring(summary.counts[static_cast<size_t>(Outcome::Compared)])).c_str());
                    allFound &= (foundMs >= 0 && foundMs <= 5000);
                }
            }
            Assert::IsTrue(allFound, L"どのずるも 5秒以内に見つける");
        }

        // 1件だけの大きなずれ（ロスで間が空いた時など）では疑わない
        TEST_METHOD(SingleLargeGapIsNotEnough)
        {
            auto packets = Drive(OFFICIAL_CAR_PARAMS, Weaving, LONG_RUN_STEPS, CLIENT, LongRunStart());
            // 途中の1件の位置を 20 ずらす
            packets[100].state.posX = static_cast<int16_t>(packets[100].state.posX + 20);

            CarMotionVerifier verifier;
            Assert::AreEqual(-1, FirstSuspectedMs(packets, verifier));
            Assert::IsTrue(verifier.Summarize(CLIENT).largeGaps >= 1);
        }

        // 途中からずるを始めたら見つけ、やめても、そのレースの間は疑い続ける（中継は戻らない）
        TEST_METHOD(CheatingMidRaceIsFoundAndStaysSuspectedAfterStopping)
        {
            constexpr int CHEAT_FROM = 120;  // 2秒
            constexpr int CHEAT_UNTIL = 240; // 4秒
            const ParamsAt params = [](int step)
                {
                    return (step >= CHEAT_FROM && step < CHEAT_UNTIL) ? TopSpeedCheat() : OFFICIAL_CAR_PARAMS;
                };
            const auto packets = DriveWith(params, Weaving, LONG_RUN_STEPS, CLIENT, LongRunStart());

            CarMotionVerifier verifier;
            const uint8_t mates[] = { CLIENT };
            int32_t suspectedAt = -1, clearedAt = -1;
            for (const PacketCarUpdate& packet : packets)
            {
                const auto result = verifier.Observe(packet, mates, &OFFICIAL_CAR_PARAMS);
                const int32_t ms = static_cast<int32_t>(packet.sendTimeMs - TimeOfStep(0));
                const bool startsSuspecting = result.transition == CarMotionVerifier::Transition::Suspected
                    || result.transition == CarMotionVerifier::Transition::Locked;
                if (startsSuspecting && suspectedAt < 0) suspectedAt = ms;
                if (result.transition == CarMotionVerifier::Transition::Cleared && clearedAt < 0) clearedAt = ms;
            }
            const int32_t cheatFromMs = static_cast<int32_t>(TimeOfStep(CHEAT_FROM) - TimeOfStep(0));
            const int32_t cheatUntilMs = static_cast<int32_t>(TimeOfStep(CHEAT_UNTIL) - TimeOfStep(0));
            Logger::WriteMessage((L"cheat from " + std::to_wstring(cheatFromMs) + L" to " + std::to_wstring(cheatUntilMs)
                + L" ms: suspected at " + std::to_wstring(suspectedAt) + L" cleared at " + std::to_wstring(clearedAt)).c_str());

            Assert::IsTrue(suspectedAt > cheatFromMs, L"ずるを始める前は疑わない");
            Assert::IsTrue(suspectedAt < cheatFromMs + 2000, L"始めてから2秒以内に見つける");
            Assert::AreEqual(-1, clearedAt, L"ずるをやめても、そのレースの間は戻さない");
            Assert::IsTrue(verifier.IsSuspected(CLIENT));
        }

        // 加速の改ざんのように「ずれる時とずれない時を繰り返す」人も、一度疑ったら、そのレースの間は戻さない
        // （本物のゲームで、加速 x2 の bot が 疑う → 戻す を6回繰り返し、他の人の画面で消えては飛んで戻ってきた）
        TEST_METHOD(OnOffCheaterIsNotRelayedAgain)
        {
            // 止まった車（正直なら、ずれは 0）。ずれる時間と、ずれない時間を3回繰り返す（ずれない時間は、以前なら戻していた長さ）
            constexpr size_t BURST = 30;  // ずれる件数（1件おきに位置を 20 ずらすので、比べるたびに大きくずれる）
            constexpr size_t CALM = 150;  // ずれない件数（5秒。疑うのをやめるのに足りる）
            auto packets = Drive(OFFICIAL_CAR_PARAMS, [](int) { return CarInputState{}; }, static_cast<int>((BURST + CALM) * 3 * 2 + 20));
            for (size_t cycle = 0; cycle < 3; ++cycle)
            {
                const size_t from = 10 + cycle * (BURST + CALM);
                for (size_t i = from; i < from + BURST; i += 2)
                {
                    packets[i].state.posX = static_cast<int16_t>(packets[i].state.posX + 20);
                }
            }

            CarMotionVerifier verifier;
            const uint8_t mates[] = { CLIENT };
            std::wstring sequence;
            for (const PacketCarUpdate& packet : packets)
            {
                switch (verifier.Observe(packet, mates, &OFFICIAL_CAR_PARAMS).transition)
                {
                case CarMotionVerifier::Transition::Suspected: sequence += L"S"; break;
                case CarMotionVerifier::Transition::Locked:    sequence += L"L"; break;
                case CarMotionVerifier::Transition::Cleared:   sequence += L"C"; break;
                default: break;
                }
            }
            Logger::WriteMessage((L"transitions: " + sequence).c_str());

            Assert::AreEqual(std::wstring(L"L"), sequence, L"最初に疑った時に決め、ずれない時間があっても戻さない");
            Assert::IsTrue(verifier.IsSuspected(CLIENT), L"最後まで疑い続ける");
            Assert::IsTrue(verifier.Summarize(CLIENT).isLocked);

            verifier.ResetClient(CLIENT);
            Assert::IsFalse(verifier.IsSuspected(CLIENT), L"次のレースは、疑っていない状態から始める");
        }

        TEST_METHOD(ResetClearsTheSuspicion)
        {
            CarMotionVerifier verifier;
            Assert::IsTrue(FirstSuspectedMs(Drive(TopSpeedCheat(), Weaving, LONG_RUN_STEPS, CLIENT, LongRunStart()), verifier) >= 0);
            verifier.ResetClient(CLIENT);
            Assert::IsFalse(verifier.IsSuspected(CLIENT), L"次のレースは疑っていない状態から始める");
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
