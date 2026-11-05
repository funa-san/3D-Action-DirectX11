/**
 * @file LoopbackRaceTests.cpp
 * @brief 本物のサーバーと bot を同じプロセスで動かし、入室から結果までを通しで確かめる
 * @details
 * ユニットテストは部品ごとに正しいかを見る。ここでは部品が正しくつながっているかを見る
 * （パケットの種類の取り違え、送る順番、トークン、時計合わせ、GO の時刻の変換など）。
 * スレッドは使わない。サーバーの1ティックと bot の Update を交互に呼ぶので、毎回同じ順番で進む
 */
#include <CppUnitTest.h>

#include "BotClient.h"
#include "GameServer.h"
#include "NetworkClock.h"

#include <Windows.h>

#include <memory>
#include <vector>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace LoopbackRaceTests
{
    constexpr uint32_t JOIN_INTERVAL_MS = 300;   ///< 1人目がホストになるよう、少しずつずらして入れる
    constexpr uint32_t RACE_TIMEOUT_MS = 60'000; ///< 1レースにかかる時間（GO まで6秒 + 走る6秒 + 結果まで3秒 + 結果を見る2秒）に十分な余裕

    /**
     * @brief テスト用の短いレースの設定
     * @details
     * 1周を短くしてすぐ終わるようにする。座標は 60回/秒 送る
     * （1回に進む量が箱の判定の幅 ITEM_PROGRESS_TOLERANCE より十分小さくないと、正しい請求でも「遠かった」と判定される）
     */
    BotOptions MakeShortRaceOptions(uint16_t port, int botCount)
    {
        BotOptions options;
        options.serverPort = port;
        options.botCount = botCount;
        options.raceCount = 1;
        options.lapLength = 6000.0f;
        options.speedPerSec = 3000.0f;
        options.sendRateHz = 60.0f;
        return options;
    }

    /**
     * @brief サーバーを開き、bot を全員が終わるまで動かす
     * @return 終わった bot（失敗していても返す。何が起きたかは各 bot の計測結果で確かめる）
     */
    std::vector<std::unique_ptr<BotClient>> RunRace(const BotOptions& options)
    {
        GameServer server;
        Assert::IsTrue(server.Init(options.serverPort, std::nullopt), L"server could not open the port");

        std::vector<std::unique_ptr<BotClient>> bots;
        const uint32_t startMs = NetworkClock::NowMs();
        uint32_t nextJoinMs = startMs;

        while (true)
        {
            const uint32_t nowMs = NetworkClock::NowMs();

            if (bots.size() < static_cast<size_t>(options.botCount) && static_cast<int32_t>(nowMs - nextJoinMs) >= 0)
            {
                bots.push_back(std::make_unique<BotClient>(static_cast<int>(bots.size()), options));
                bots.back()->Start();
                nextJoinMs = nowMs + JOIN_INTERVAL_MS;
            }

            Assert::IsTrue(server.Tick(1), L"server loop failed");
            for (const auto& bot : bots) bot->Update(NetworkClock::NowMs());

            bool isEveryoneFinished = (bots.size() == static_cast<size_t>(options.botCount));
            for (const auto& bot : bots) isEveryoneFinished = isEveryoneFinished && bot->IsFinished();
            if (isEveryoneFinished) break;

            if (nowMs - startMs > RACE_TIMEOUT_MS)
            {
                for (const auto& bot : bots) bot->Abort("timed out");
                break;
            }
        }

        // 最後に送ったもの（ロビーへ戻る・切断）をサーバーが受け取って片付けるまで、少しだけ回す
        for (int i = 0; i < 10; ++i) server.Tick(1);
        return bots;
    }

    /// @brief bot が失敗していないことを確かめる（失敗していれば理由を出す）
    void AssertSucceeded(const BotClient& bot)
    {
        const std::wstring failure(bot.GetReport().failure.begin(), bot.GetReport().failure.end());
        Assert::IsFalse(bot.HasFailed(), failure.c_str());
    }

    /// @brief 2つの結果が同じか（着順・ID・タイム）
    void AssertSameResult(const PacketRaceResult& a, const PacketRaceResult& b)
    {
        Assert::AreEqual(static_cast<int>(a.entryCount), static_cast<int>(b.entryCount));
        for (int i = 0; i < a.entryCount; ++i)
        {
            Assert::AreEqual(static_cast<int>(a.entries[i].clientId), static_cast<int>(b.entries[i].clientId));
            Assert::AreEqual(static_cast<uint32_t>(a.entries[i].finishTimeMs), static_cast<uint32_t>(b.entries[i].finishTimeMs));
        }
    }

    TEST_CLASS(LoopbackRaceTests)
    {
    public:
        TEST_METHOD(TwoBotsCompleteRaceAndAgreeOnResult)
        {
            const auto bots = RunRace(MakeShortRaceOptions(50321, 2));

            int itemWins = 0;
            for (const auto& bot : bots)
            {
                AssertSucceeded(*bot);

                const BotReport& report = bot->GetReport();
                Assert::AreEqual(1, report.racesCompleted);
                Assert::AreEqual(1, report.racesFinished, L"the server did not confirm the finish");

                // 時計合わせの Ping が往復し、相手の座標がサーバー経由で届いている
                Assert::IsFalse(report.rttMs.IsEmpty());
                Assert::IsTrue(report.carUpdatesReceived > 0);

                // 正しく走って正しい時刻で請求したのだから、「その場にいなかった」と断られてはいけない
                Assert::AreEqual(0, report.itemRejected, L"a valid item claim was rejected");
                itemWins += report.itemWins;
            }

            // 結果はサーバーが1回だけ決めて全員に配る。全員に同じものが届いている
            AssertSameResult(bots[0]->GetReport().results.at(0), bots[1]->GetReport().results.at(0));
            Assert::IsTrue(itemWins > 0, L"no item box was decided");
        }

        TEST_METHOD(RaceCompletesOnLossyDelayedLink)
        {
            // 座標の 20% を捨て、100〜150ms 遅らせても、全員が完走と認められ、同じ結果を受け取る
            BotOptions options = MakeShortRaceOptions(50322, 2);
            options.lossRate = 0.2f;
            options.delayMs = 100;
            options.jitterMs = 50;

            const auto bots = RunRace(options);

            uint64_t dropped = 0;
            for (const auto& bot : bots)
            {
                AssertSucceeded(*bot);
                Assert::AreEqual(1, bot->GetReport().racesFinished, L"the server did not confirm the finish");
                dropped += bot->GetReport().carUpdatesDropped;

                // 座標は遅れて届いても、請求は正しい。サーバーは古い座標で判定せず、その時刻の座標が届くのを待つ
                Assert::AreEqual(0, bot->GetReport().itemRejected, L"a valid item claim was rejected on a delayed link");
            }

            AssertSameResult(bots[0]->GetReport().results.at(0), bots[1]->GetReport().results.at(0));

            // 回線の再現が本当に効いていた（効いていなければ、このテストは普通の回線のテストと同じになってしまう）
            Assert::IsTrue(dropped > 0);
        }
    };
}
