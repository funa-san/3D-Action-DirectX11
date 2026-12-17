/**
 * @file ItemWindowSweepTests.cpp
 * @brief アイテムの取り合いの「窓の長さ」を変えながら、公平さと待ち時間を測る
 * @details
 * 審査会で「妥協の閾値を出して、お互いに一番気持ちいい所を調べて実装する」と助言をもらった。
 * 窓を長くすると、回線の遅い人の請求も間に合って公平になるが、結果が確定するのが遅くなる。短くすると速いが、
 * 先に触った人が負けることが増える。この引っ張り合いを、同じ取り合いの場面（乱数の種を固定）に対して
 * 窓の長さだけを変えて繰り返し、数字にする。
 *
 * ItemArbiter はソケットを知らず、時刻を引数でもらうので、通信なしで何千回でも再現できる。
 * 結果は ItemWindowSweep.csv（テストの実行フォルダ。場所はテストの出力に出す）に書く。
 *
 * 作りの前提（本物と違う所）:
 *  - 2人が同じ箱を、最大 TOUCH_SPREAD_MS 離れた時刻に触る（触った時刻は一様な乱数）
 *  - 請求（TCP）・座標（UDP）・結果の返事の遅れは「片道の基準 + 0〜ジッター」。再送や順序の入れ替わりは入れていない
 *  - 座標は POSITION_INTERVAL_MS ごとに届く。ロスは一定の確率で抜く
 *  - 時計の誤差は、その人の請求と座標の時刻に同じだけ乗せる（本物の ClockSync と同じく、請求と座標の間では打ち消し合う）
 */
#include "Support/TestHelpers.h"
#include "Item/ItemArbiter.h"

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <memory>
#include <random>
#include <sstream>
#include <string>
#include <vector>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace ItemWindowSweepTests
{
    constexpr uint8_t BOX = 1;
    constexpr float BOX_LAP_POINT = ITEM_BOXES[BOX].lapPoint;

    constexpr uint64_t GO = TestHelpers::T0;
    constexpr uint64_t TOUCH_BASE_MS = GO + 3000;     ///< 1人目が触る時刻
    constexpr int TOUCH_SPREAD_MS = 100;              ///< 2人目は、1人目の前後これだけの範囲で触る
    constexpr uint64_t POSITION_INTERVAL_MS = 50;     ///< 座標が届く間隔
    constexpr int TRIALS = 2000;                      ///< 1つの組み合わせで繰り返す取り合いの数
    constexpr int GAUGE_MS = 500;                     ///< 取得中のゲージの長さ（これを超えると、ゲージに収まらない）
    constexpr uint32_t SEED = 20261110;               ///< 乱数の種（窓の長さが違っても、同じ取り合いを再現する）

    /// @brief 回線の場面
    struct Scenario
    {
        const char* id;      ///< CSV に書く名前
        int delayA;          ///< 1人目の片道の基準（ms）
        int delayB;          ///< 2人目の片道の基準（ms）
        int jitterMs;        ///< 片道に足す 0〜この値の揺れ（ms）
        int clockErrMs;      ///< 時計の誤差（± この値の範囲、ms）
        int positionLossPct; ///< 座標が落ちる割合（%）
    };

    constexpr Scenario SCENARIOS[] = {
        { "same_line_20ms",  20,  20,  5,  0, 0 },
        { "diff_60ms",       20,  80,  5,  0, 0 },
        { "diff_130ms",      20, 150, 10,  0, 0 },
        { "jitter_30ms",     40,  40, 30,  0, 0 },
        { "loss_5pct",       20,  80, 10,  0, 5 },
        { "clock_err_10ms",  20,  20,  5, 10, 0 },
    };

    /// @brief 試す窓の長さ（0 は「窓なし＝届いた順で決める」の比べる基準）
    constexpr uint32_t WINDOWS_MS[] = { 0, 25, 50, 75, 100, 150, 200, 300 };

    /// @brief 1つの組み合わせの結果
    struct Result
    {
        const char* scenarioId = "";
        uint32_t windowMs = 0;
        int trials = 0;
        double unfairPct = 0.0;      ///< 先に触った人が負けた割合（公平さ。低いほど良い）
        double undecidedPct = 0.0;   ///< 決まらなかった割合
        int64_t confirmP50Ms = 0;    ///< 勝った人が触ってから、結果が届くまでの時間（中央値）
        int64_t confirmP95Ms = 0;    ///< 同じく、遅い方から5%の境目
        double gaugeOverPct = 0.0;   ///< 結果が GAUGE_MS に間に合わなかった割合
        double reorderedPct = 0.0;   ///< 届いた順と時刻順で勝者が変わった割合（時刻で決めたことが効いた数）
        double tooLatePct = 0.0;     ///< 窓に遅れて断られた、先に触っていた請求の割合
    };

    /// @brief 時刻順に処理する出来事（座標が届く、請求が届く）
    struct Event
    {
        uint64_t at;         ///< 届いたサーバー時刻
        int kind;            ///< 0 = 座標、1 = 請求（同じ時刻なら座標を先に処理する）
        int player;          ///< 0 = 1人目、1 = 2人目
        uint64_t stateTime;  ///< 座標の場合、その状態を計算した時刻（時計の誤差込み）
    };

    inline int64_t Percentile(std::vector<int64_t>& values, double p)
    {
        if (values.empty()) return -1;
        std::sort(values.begin(), values.end());
        const size_t index = static_cast<size_t>(p * static_cast<double>(values.size() - 1));
        return values[index];
    }

    /// @brief 1つの場面・1つの窓の長さで、TRIALS 回の取り合いを再現して数える
    inline Result RunTrials(const Scenario& scenario, uint32_t windowMs)
    {
        ItemArbiterConfig config;
        config.decisionWindowMs = windowMs;

        ItemArbiter arbiter(config);
        auto trail = std::make_unique<ProgressTrail>(); // 256人分あるので大きい。ヒープに置く
        std::vector<ItemDecision> decisions;
        std::vector<ItemDeferredClaim> deferred;

        // 同じ場面を、窓の長さが違っても繰り返せるよう、乱数は取り合いの前にすべて引く
        std::mt19937 rng(SEED);
        std::uniform_int_distribution<int> touchDiff(-TOUCH_SPREAD_MS, TOUCH_SPREAD_MS);
        std::uniform_int_distribution<int> jitter(0, scenario.jitterMs);
        std::uniform_int_distribution<int> clockErr(-scenario.clockErrMs, scenario.clockErrMs);
        std::uniform_int_distribution<int> phase(0, static_cast<int>(POSITION_INTERVAL_MS) - 1);
        std::uniform_int_distribution<int> percent(0, 99);

        Result result;
        result.scenarioId = scenario.id;
        result.windowMs = windowMs;
        result.trials = TRIALS;

        int unfair = 0;
        int undecided = 0;
        int gaugeOver = 0;
        int reordered = 0;
        int tooLate = 0;
        std::vector<int64_t> confirms;
        confirms.reserve(TRIALS);

        for (int trial = 0; trial < TRIALS; ++trial)
        {
            const int baseDelay[2] = { scenario.delayA, scenario.delayB };

            uint64_t touchMs[2];
            touchMs[0] = TOUCH_BASE_MS;
            touchMs[1] = static_cast<uint64_t>(static_cast<int64_t>(TOUCH_BASE_MS) + touchDiff(rng));

            int offsetMs[2];
            int claimDelay[2];
            int downDelay[2];
            int positionDelay[2];
            int positionPhase[2];
            for (int p = 0; p < 2; ++p)
            {
                offsetMs[p] = clockErr(rng);
                claimDelay[p] = baseDelay[p] + jitter(rng);
                downDelay[p] = baseDelay[p] + jitter(rng);
                positionDelay[p] = baseDelay[p] + jitter(rng);
                positionPhase[p] = phase(rng);
            }

            // 出来事を作る（座標は、触る少し前から結果が決まるまで届き続ける）
            std::vector<Event> events;
            for (int p = 0; p < 2; ++p)
            {
                const uint64_t from = TOUCH_BASE_MS - 300 + static_cast<uint64_t>(positionPhase[p]);
                const uint64_t to = TOUCH_BASE_MS + TOUCH_SPREAD_MS + 1200;
                for (uint64_t t = from; t <= to; t += POSITION_INTERVAL_MS)
                {
                    if (percent(rng) < scenario.positionLossPct) continue;
                    const uint64_t stateTime = static_cast<uint64_t>(static_cast<int64_t>(t) + offsetMs[p]);
                    events.push_back(Event{ t + static_cast<uint64_t>(positionDelay[p]), 0, p, stateTime });
                }
                events.push_back(Event{ touchMs[p] + static_cast<uint64_t>(claimDelay[p]), 1, p, 0 });
            }
            std::sort(events.begin(), events.end(), [](const Event& a, const Event& b)
                {
                    if (a.at != b.at) return a.at < b.at;
                    if (a.kind != b.kind) return a.kind < b.kind;
                    return a.player < b.player;
                });

            // 取り合いを1msずつ進める
            arbiter.Start(GO);
            trail->Forget(1);
            trail->Forget(2);

            size_t next = 0;
            uint64_t now = events.front().at;
            const uint64_t endAt = events.back().at + windowMs + config.positionWaitMs + 100;
            bool isDecided = false;
            uint64_t decidedAt = 0;
            ItemDecision decision{};

            for (; now <= endAt && !isDecided; ++now)
            {
                while (next < events.size() && events[next].at <= now)
                {
                    const Event& event = events[next++];
                    const uint8_t clientId = static_cast<uint8_t>(event.player + 1);
                    if (event.kind == 0)
                    {
                        trail->Record(clientId, static_cast<uint32_t>(event.stateTime), BOX_LAP_POINT, now);
                    }
                    else
                    {
                        const uint32_t claimedTouch = static_cast<uint32_t>(
                            static_cast<int64_t>(touchMs[event.player]) + offsetMs[event.player]);
                        arbiter.Claim(clientId, BOX, claimedTouch, *trail, now);
                    }
                }

                decisions.clear();
                deferred.clear();
                arbiter.Update(now, *trail, decisions, deferred);
                if (!decisions.empty())
                {
                    isDecided = true;
                    decidedAt = now;
                    decision = decisions.front();
                }
            }

            const ItemArbiterStats& stats = arbiter.GetStats();
            reordered += stats.reordered;
            tooLate += stats.tooLate;

            if (!isDecided)
            {
                ++undecided;
                continue;
            }

            // 本当に先に触った人（同じ時刻なら ID の小さい人）
            const uint8_t trueWinnerId = (touchMs[1] < touchMs[0]) ? 2 : 1;
            if (decision.winnerId != trueWinnerId) ++unfair;

            // 勝った人が触ってから、結果が自分の画面に届くまで
            const int winner = static_cast<int>(decision.winnerId) - 1;
            const int64_t confirmMs = static_cast<int64_t>(decidedAt) + downDelay[winner]
                - static_cast<int64_t>(touchMs[winner]);
            confirms.push_back(confirmMs);
            if (confirmMs > GAUGE_MS) ++gaugeOver;
        }

        const double n = static_cast<double>(TRIALS);
        result.unfairPct = 100.0 * unfair / n;
        result.undecidedPct = 100.0 * undecided / n;
        result.gaugeOverPct = 100.0 * gaugeOver / n;
        result.reorderedPct = 100.0 * reordered / n;
        result.tooLatePct = 100.0 * tooLate / n;
        result.confirmP50Ms = Percentile(confirms, 0.50);
        result.confirmP95Ms = Percentile(confirms, 0.95);
        return result;
    }

    TEST_CLASS(ItemWindowSweepTests)
    {
    public:
        TEST_METHOD(SweepWindowLengthAndWriteCsv)
        {
            std::vector<Result> results;
            for (const Scenario& scenario : SCENARIOS)
            {
                for (const uint32_t windowMs : WINDOWS_MS)
                {
                    results.push_back(RunTrials(scenario, windowMs));
                }
            }

            const std::filesystem::path path = std::filesystem::absolute("ItemWindowSweep.csv");
            std::ofstream csv(path);
            Assert::IsTrue(csv.is_open(), L"ItemWindowSweep.csv を書けない");

            csv << "scenario,window_ms,trials,unfair_pct,undecided_pct,confirm_p50_ms,confirm_p95_ms,"
                   "gauge_over_pct,reordered_pct,too_late_pct\n";
            csv << std::fixed << std::setprecision(2);

            std::ostringstream log;
            log << std::fixed << std::setprecision(2);
            log << "scenario / window / unfair% / p50 / p95 / gaugeOver%\n";
            for (const Result& r : results)
            {
                csv << r.scenarioId << ',' << r.windowMs << ',' << r.trials << ',' << r.unfairPct << ','
                    << r.undecidedPct << ',' << r.confirmP50Ms << ',' << r.confirmP95Ms << ','
                    << r.gaugeOverPct << ',' << r.reorderedPct << ',' << r.tooLatePct << '\n';
                log << r.scenarioId << " / " << r.windowMs << "ms / " << r.unfairPct << " / "
                    << r.confirmP50Ms << " / " << r.confirmP95Ms << " / " << r.gaugeOverPct << '\n';
            }
            csv.close();

            Logger::WriteMessage(log.str().c_str());
            Logger::WriteMessage(("CSV: " + path.string() + "\n").c_str());

            // 窓を長くしても、窓なし（届いた順）より不公平にはならない（回線に差がある場面）
            auto find = [&](const char* id, uint32_t windowMs) -> const Result&
                {
                    for (const Result& r : results)
                    {
                        if (std::string(r.scenarioId) == id && r.windowMs == windowMs) return r;
                    }
                    Assert::Fail(L"結果が見つからない");
                    return results.front();
                };
            Assert::IsTrue(find("diff_60ms", 100).unfairPct <= find("diff_60ms", 0).unfairPct,
                L"回線の差が60msの場面で、窓100msが窓なしより不公平になっている");
            Assert::IsTrue(find("diff_130ms", 300).unfairPct <= find("diff_130ms", 0).unfairPct,
                L"回線の差が130msの場面で、窓300msが窓なしより不公平になっている");
        }
    };
}
