#include "BotSummary.h"

#include <algorithm>
#include <cstdio>

namespace
{
    /// @brief 2つの結果が同じか（着順・ID・タイム）
    bool IsSameResult(const PacketRaceResult& a, const PacketRaceResult& b)
    {
        if (a.entryCount != b.entryCount) return false;
        for (int i = 0; i < a.entryCount && i < MAX_RESULT_ENTRIES; ++i)
        {
            if (a.entries[i].clientId != b.entries[i].clientId) return false;
            if (a.entries[i].finishTimeMs != b.entries[i].finishTimeMs) return false;
        }
        return true;
    }

    /**
     * @brief 同じレースの結果が、全 bot で食い違っていないかを数える
     * @details 結果はサーバーが1回だけ決めて全員に配る。食い違えば、どこかで配り方か受け取り方が壊れている
     * @return 食い違ったレースの数
     */
    int CountResultMismatches(const std::vector<std::unique_ptr<BotClient>>& bots)
    {
        size_t raceCount = 0;
        for (const auto& bot : bots) raceCount = (std::max)(raceCount, bot->GetReport().results.size());

        int mismatches = 0;
        for (size_t race = 0; race < raceCount; ++race)
        {
            const PacketRaceResult* first = nullptr;
            for (const auto& bot : bots)
            {
                const std::vector<PacketRaceResult>& results = bot->GetReport().results;
                if (race >= results.size()) continue;

                if (first == nullptr)                         first = &results[race];
                else if (!IsSameResult(*first, results[race])) { ++mismatches; break; }
            }
        }
        return mismatches;
    }

    /// @brief 割合を % で（分母が 0 なら 0）
    double Percent(uint64_t part, uint64_t whole)
    {
        return (whole == 0) ? 0.0 : 100.0 * static_cast<double>(part) / static_cast<double>(whole);
    }
}

bool PrintSummary(const std::vector<std::unique_ptr<BotClient>>& bots, const BotOptions& options, uint32_t elapsedMs)
{
    std::printf("\n==================== DriftBot summary ====================\n");
    std::printf("Server        %s:%u\n", options.serverIp.c_str(), static_cast<unsigned>(options.serverPort));
    std::printf("Bots / races  %d / %d\n", options.botCount, options.raceCount);
    std::printf("Link          loss %.1f%%, delay %u ms, jitter %u ms (applied to sent CarUpdates)\n",
        options.lossRate * 100.0, options.delayMs, options.jitterMs);
    std::printf("Elapsed       %u m %02u s\n\n", elapsedMs / 60000, (elapsedMs / 1000) % 60);

    std::printf("Bot  Client  Races  Finished  RTT p50/p95  Age p50/p95  Sent    Dropped  Recv    Missing  Items won/claimed/rejected  Status\n");

    LatencySamples allRtt;
    LatencySamples allAge;
    LatencySamples allItemResult;
    int itemClaims = 0, itemUnanswered = 0;
    uint64_t reliableFirstSends = 0, reliableResends = 0;
    uint64_t sent = 0, dropped = 0, received = 0, missing = 0, reordered = 0;
    int failures = 0;
    int incompleteBots = 0;

    for (size_t i = 0; i < bots.size(); ++i)
    {
        const BotReport& r = bots[i]->GetReport();
        const bool isComplete = (r.racesCompleted >= options.raceCount && r.racesFinished >= options.raceCount);

        std::printf("%-4zu %-7d %-6d %-9d %4d/%-6d %5d/%-6d %-7llu %-8llu %-7llu %-8llu %4d/%d/%-19d %s\n",
            i + 1, static_cast<int>(bots[i]->GetClientId()),
            r.racesCompleted, r.racesFinished,
            r.rttMs.Percentile(0.5), r.rttMs.Percentile(0.95),
            r.stateAgeMs.Percentile(0.5), r.stateAgeMs.Percentile(0.95),
            static_cast<unsigned long long>(r.carUpdatesSent), static_cast<unsigned long long>(r.carUpdatesDropped),
            static_cast<unsigned long long>(r.carUpdatesReceived), static_cast<unsigned long long>(r.carUpdatesMissing),
            r.itemWins, r.itemClaims, r.itemRejected,
            !r.failure.empty() ? ("FAILED: " + r.failure).c_str() : (isComplete ? "ok" : "incomplete"));

        allRtt.Append(r.rttMs);
        allAge.Append(r.stateAgeMs);
        allItemResult.Append(r.itemResultMs);
        itemClaims += r.itemClaims;
        itemUnanswered += r.itemUnanswered;
        reliableFirstSends += bots[i]->GetReliableStats().firstSends;
        reliableResends += bots[i]->GetReliableStats().resends;
        sent += r.carUpdatesSent;
        dropped += r.carUpdatesDropped;
        received += r.carUpdatesReceived;
        missing += r.carUpdatesMissing;
        reordered += r.carUpdatesReordered;
        if (!r.failure.empty()) ++failures;
        if (!isComplete) ++incompleteBots;
    }

    const int mismatches = CountResultMismatches(bots);

    std::printf("\nRTT (ms)        p50 %d, p95 %d, max %d  (%zu pings)\n",
        allRtt.Percentile(0.5), allRtt.Percentile(0.95), allRtt.Max(), allRtt.GetCount());
    std::printf("State age (ms)  p50 %d, p95 %d, max %d  (time from computing a car state to another bot receiving it)\n",
        allAge.Percentile(0.5), allAge.Percentile(0.95), allAge.Max());
    std::printf("CarUpdates      sent %llu, dropped by link %llu (%.1f%%), received %llu, lost after send %llu (%.1f%%), reordered %llu\n",
        static_cast<unsigned long long>(sent), static_cast<unsigned long long>(dropped), Percent(dropped, sent + dropped),
        static_cast<unsigned long long>(received), static_cast<unsigned long long>(missing), Percent(missing, received + missing),
        static_cast<unsigned long long>(reordered));
    // RUDP と TCP を比べる数字。送り方はサーバーの起動引数で決まり、全員同じ（入室許可で伝わる）
    const bool isRudp = !bots.empty() && bots.front()->GetItemTransport() == ItemTransport::Rudp;
    std::printf("Item result (ms) [%s]  mean %.1f, p50 %d, p95 %d, p99 %d, max %d, over 250 ms %zu  (%zu of %d claims answered, %d unanswered; time from claim to that box's result, incl. the 100 ms window)\n",
        isRudp ? "RUDP" : "TCP",
        allItemResult.Mean(), allItemResult.Percentile(0.5), allItemResult.Percentile(0.95), allItemResult.Percentile(0.99),
        allItemResult.Max(), allItemResult.CountAbove(250),
        allItemResult.GetCount(), itemClaims, itemUnanswered);
    if (isRudp)
    {
        std::printf("RUDP (clients)  first sends %llu, resends %llu (%.1f%%)\n",
            static_cast<unsigned long long>(reliableFirstSends), static_cast<unsigned long long>(reliableResends),
            Percent(reliableResends, reliableFirstSends));
    }
    std::printf("Results agree   %s\n", mismatches == 0 ? "yes" : "NO");

    const bool passed = (failures == 0 && incompleteBots == 0 && mismatches == 0);
    std::printf("\nResult: %s\n", passed ? "PASS" : "FAIL");
    if (!passed)
    {
        std::printf("  failed bots %d, bots that did not finish every race %d, races with different results %d\n",
            failures, incompleteBots, mismatches);
    }
    return passed;
}
