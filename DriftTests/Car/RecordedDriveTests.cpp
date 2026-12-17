/**
 * @file RecordedDriveTests.cpp
 * @brief 実際に走った記録で、デッドレコニングの4つの方式のずれを比べる
 * @details
 * RemotePredictionTests は「操作が変わらない」という物理の方式に一番有利な条件で、式が正しいかを確かめる。
 * こちらは方式の良し悪しを比べるので、人が走った記録（操作の変化・スピン・ダート・量子化の誤差が入る）に、
 * 回線の遅れ・揺れ・ロスを掛ける。どの方式にも、同じパケットが同じ時刻に届く。
 * 測るのは先読みした位置と本当の位置のずれ（見た目を滑らかにする Projective Velocity Blending は入れない）
 */
#include <CppUnitTest.h>

#include "Support/CarTestData.h"
#include "Support/RecordedDrive.h"
#include "Domain/Car/RemotePrediction.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <random>
#include <string>
#include <vector>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;
using namespace RemotePrediction;

namespace RecordedDriveTests
{
    /// @brief 記録した時（2026-12-01）の性能。サイドブレーキで減速しなかった頃の走りなので、減速だけ外す
    const CarPhysicsParams PARAMS = []
        {
            CarPhysicsParams params = CarTestData::MakeParams();
            params.handbrakeDrag = 1.0f;
            return params;
        }();

    constexpr float CAR_LENGTH = 280.0f;
    constexpr uint32_t SEED = 20261207; ///< 乱数の種（毎回同じ揺れとロスにする）

    /// @brief 回線の場面
    struct Link
    {
        const wchar_t* name;
        int delayMs;  ///< 片道の遅れ
        int jitterMs; ///< 遅れに足す 0〜この値の揺れ
        int lossPct;  ///< 落ちる割合（%）
    };

    constexpr Link LINKS[] = {
        { L"100ms",                   100,  0, 0 },
        { L"200ms",                   200,  0, 0 },
        { L"200ms jitter 50 loss 5%", 200, 50, 5 },
    };

    /// @brief 1つの方式のずれの集まり
    struct Errors
    {
        std::vector<float> values;

        float Mean() const
        {
            double sum = 0.0;
            for (const float value : values) sum += value;
            return values.empty() ? 0.0f : static_cast<float>(sum / static_cast<double>(values.size()));
        }

        /// @brief 悪い方から 5% の所のずれ
        float Worst5Percent() const
        {
            if (values.empty()) return 0.0f;
            std::vector<float> sorted = values;
            std::sort(sorted.begin(), sorted.end());
            return sorted[sorted.size() * 95 / 100];
        }
    };

    /// @brief 4つの方式のずれ
    struct Result
    {
        Errors none, linear, arc, physics;

        std::wstring ToText(const std::wstring& name) const
        {
            const auto text = [](const wchar_t* mode, const Errors& e)
                {
                    return std::wstring(mode) + L" " + std::to_wstring(e.Mean()) + L" (worst 5%: " + std::to_wstring(e.Worst5Percent()) + L")  ";
                };
            return L"[" + name + L"] " + std::to_wstring(physics.values.size()) + L" samples: "
                + text(L"none", none) + text(L"linear", linear) + text(L"arc", arc) + text(L"physics", physics) + L"\n";
        }
    };

    /// @brief 受け手に届くパケット1つ
    struct Arrival
    {
        int timeMs;
        const RecordedDrive::Sent* packet;
    };

    RemoteMotion ToMotion(const RecordedDrive::Sent& sent)
    {
        RemoteMotion motion;
        motion.posX = sent.posX;
        motion.posZ = sent.posZ;
        motion.velX = sent.velX * FRAMES_PER_SEC;
        motion.velZ = sent.velZ * FRAMES_PER_SEC;
        motion.yawDeg = sent.yawDeg;
        motion.input = { .accel = sent.accel, .turn = sent.turn, .handbrake = sent.handbrake, .boost = sent.boost, .spin = sent.spin };
        motion.isOnRoad = sent.isOnRoad;
        return motion;
    }

    bool IsSameInput(const RecordedDrive::Sent& a, const RecordedDrive::Sent& b)
    {
        return a.accel == b.accel && a.turn == b.turn && a.handbrake == b.handbrake && a.boost == b.boost && a.spin == b.spin;
    }

    /// @brief 最後に届いた状態から今までの間に、持ち主が操作を変えたか（受け手はまだ知らない）
    bool HasUnseenInputChange(const RecordedDrive::Sent& latest, int nowMs)
    {
        for (const RecordedDrive::Sent* sent = &latest; sent != std::end(RecordedDrive::SENT) && sent->stateMs <= nowMs; ++sent)
        {
            if (!IsSameInput(latest, *sent)) return true;
        }
        return false;
    }

    /// @brief 回線を通して、届いた順に並べる
    std::vector<Arrival> Deliver(const Link& link)
    {
        std::mt19937 random(SEED);
        std::vector<Arrival> arrivals;
        for (const RecordedDrive::Sent& sent : RecordedDrive::SENT)
        {
            // どの場面でも同じ数だけ乱数を使う
            const bool isLost = static_cast<int>(random() % 100) < link.lossPct;
            const int jitter = static_cast<int>(random() % static_cast<uint32_t>(link.jitterMs + 1));
            if (!isLost) arrivals.push_back({ sent.sentMs + link.delayMs + jitter, &sent });
        }
        std::stable_sort(arrivals.begin(), arrivals.end(), [](const Arrival& a, const Arrival& b) { return a.timeMs < b.timeMs; });
        return arrivals;
    }

    /**
     * @brief 記録の全部のステップで、先読みした位置と本当の位置を比べる
     * @param onlyUnseenInputChange true なら、受け手の知らない操作の変化がある瞬間だけを数える（物理の方式に一番不利な条件）
     */
    Result Measure(const Link& link, bool onlyUnseenInputChange)
    {
        const std::vector<Arrival> arrivals = Deliver(link);

        Result result;
        size_t next = 0;
        const RecordedDrive::Sent* latest = nullptr;
        RemoteMotion motion;

        for (const RecordedDrive::Truth& truth : RecordedDrive::TRUTH)
        {
            // この時刻までに届いたものを反映する（RemoteCarDrive::ApplyState と同じく、変化の速さは前の状態との差から求める）
            for (; next < arrivals.size() && arrivals[next].timeMs <= truth.timeMs; ++next)
            {
                const RecordedDrive::Sent* packet = arrivals[next].packet;
                if (latest && packet->sequence <= latest->sequence) continue; // 追い越された古いものは捨てる

                RemoteMotion arrived = ToMotion(*packet);
                if (latest)
                {
                    const uint32_t intervalMs = static_cast<uint32_t>(packet->stateMs - latest->stateMs);
                    arrived.yawRateDeg = EstimateYawRateDeg(motion.yawDeg, arrived.yawDeg, intervalMs);
                    arrived.courseRateDeg = EstimateCourseRateDeg(motion, arrived, intervalMs);
                }
                motion = arrived;
                latest = packet;
            }
            if (!latest) continue;
            if (onlyUnseenInputChange && !HasUnseenInputChange(*latest, truth.timeMs)) continue;

            const float ageSec = static_cast<float>(truth.timeMs - latest->stateMs) / 1000.0f;
            const auto measure = [&](Mode mode, Errors& errors)
                {
                    const RemoteMotion predicted = Predict(mode, motion, ageSec, PARAMS);
                    errors.values.push_back(std::hypot(predicted.posX - truth.posX, predicted.posZ - truth.posZ));
                };
            measure(Mode::None, result.none);
            measure(Mode::Linear, result.linear);
            measure(Mode::ArcCourse, result.arc);
            measure(Mode::Physics, result.physics);
        }
        return result;
    }

    TEST_CLASS(ModeComparisonTests)
    {
    public:
        // 物差しの確認：遅れが無ければ、送った位置と本当の位置は合う（合わなければ、下の数字はずれではなく記録の誤差）
        TEST_METHOD(RecordingIsAccurateEnoughToMeasureWith)
        {
            Errors errors;
            size_t step = 0;
            for (const RecordedDrive::Sent& sent : RecordedDrive::SENT)
            {
                while (step + 1 < std::size(RecordedDrive::TRUTH) && RecordedDrive::TRUTH[step + 1].timeMs <= sent.stateMs) ++step;
                const RecordedDrive::Truth& truth = RecordedDrive::TRUTH[step];

                // 記録の前後にはみ出したものは比べない。ステップの時刻との差（1ms 前後）は速度で埋める
                const float gapFrames = static_cast<float>(sent.stateMs - truth.timeMs) * 0.06f;
                if (gapFrames < 0.0f || gapFrames > 1.5f) continue;
                errors.values.push_back(std::hypot(sent.posX - sent.velX * gapFrames - truth.posX, sent.posZ - sent.velZ * gapFrames - truth.posZ));
            }

            Assert::IsTrue(errors.values.size() > 500);
            Assert::IsTrue(errors.Mean() < 2.0f, std::to_wstring(errors.Mean()).c_str());
        }

        // 全部の瞬間で比べる
        TEST_METHOD(PhysicsIsTheMostAccurateOnARealDrive)
        {
            for (const Link& link : LINKS)
            {
                const Result result = Measure(link, false);
                const std::wstring text = result.ToText(link.name);
                Logger::WriteMessage(text.c_str());

                Assert::IsTrue(result.physics.values.size() > 1000, text.c_str());
                Assert::IsTrue(result.physics.Mean() < result.arc.Mean(), text.c_str());
                Assert::IsTrue(result.arc.Mean() < result.linear.Mean(), text.c_str());
                Assert::IsTrue(result.linear.Mean() < result.none.Mean(), text.c_str());

                // ふだんのずれは、車の長さの1割まで
                Assert::IsTrue(result.physics.Mean() < CAR_LENGTH * 0.1f, text.c_str());
            }
        }

        // 一番不利な条件：受け手の知らない操作の変化がある瞬間だけで比べても、ほかの方式に負けない
        TEST_METHOD(PhysicsIsStillTheBestRightAfterTheInputChanges)
        {
            for (const Link& link : LINKS)
            {
                const Result result = Measure(link, true);
                const std::wstring text = result.ToText(std::wstring(link.name) + L", input changed");
                Logger::WriteMessage(text.c_str());

                Assert::IsTrue(result.physics.values.size() > 100, text.c_str());
                Assert::IsTrue(result.physics.Mean() < result.arc.Mean(), text.c_str());
                Assert::IsTrue(result.physics.Mean() < result.linear.Mean(), text.c_str());
                Assert::IsTrue(result.physics.Mean() < result.none.Mean(), text.c_str());
            }
        }
    };
}
