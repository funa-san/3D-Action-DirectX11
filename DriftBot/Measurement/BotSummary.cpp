#include "Measurement/BotSummary.h"

#include <algorithm>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <string>

namespace
{
    /// @brief 全 bot の数字を足し合わせたもの（画面の表示と CSV の両方で使う）
    struct RunTotals
    {
        LatencySamples rtt;
        LatencySamples age;
        LatencySamples jitter;
        LatencySamples lossBursts;
        LatencySamples itemResult;
        int itemClaims = 0;
        int itemUnanswered = 0;
        uint64_t reliableFirstSends = 0;
        uint64_t reliableResends = 0;
        uint64_t sent = 0;
        uint64_t dropped = 0;
        uint64_t received = 0;
        uint64_t missing = 0;
        uint64_t reordered = 0;
    };

    RunTotals CollectTotals(const std::vector<std::unique_ptr<BotClient>>& bots)
    {
        RunTotals t;
        for (const auto& bot : bots)
        {
            const BotReport& r = bot->GetReport();
            t.rtt.Append(r.rttMs);
            t.age.Append(r.stateAgeMs);
            t.jitter.Append(r.jitterMs);
            t.lossBursts.Append(r.lossBurstLength);
            t.itemResult.Append(r.itemResultMs);
            t.itemClaims += r.itemClaims;
            t.itemUnanswered += r.itemUnanswered;
            t.reliableFirstSends += bot->GetReliableStats().firstSends;
            t.reliableResends += bot->GetReliableStats().resends;
            t.sent += r.carUpdatesSent;
            t.dropped += r.carUpdatesDropped;
            t.received += r.carUpdatesReceived;
            t.missing += r.carUpdatesMissing;
            t.reordered += r.carUpdatesReordered;
        }
        return t;
    }

    /// @brief CSV の1つのマスに入れる文字（, や " があれば " で囲む）
    std::string CsvText(const std::string& text)
    {
        if (text.find_first_of(",\"\n") == std::string::npos) return text;
        std::string quoted = "\"";
        for (const char c : text)
        {
            if (c == '"') quoted += '"';
            quoted += c;
        }
        return quoted + "\"";
    }

    /// @brief 書き込む先のフォルダーが無ければ作る（ofstream はフォルダーまでは作らない）
    void CreateParentFolder(const std::string& path)
    {
        const std::filesystem::path parent = std::filesystem::path(path).parent_path();
        std::error_code error;
        if (!parent.empty()) std::filesystem::create_directories(parent, error);
    }

    /// @brief 今の日時（2026-12-04 15:30:00 の形）
    std::string NowText()
    {
        const std::time_t now = std::time(nullptr);
        std::tm local{};
        localtime_s(&local, &now);
        char buffer[32];
        std::strftime(buffer, sizeof(buffer), "%Y-%m-%d %H:%M:%S", &local);
        return buffer;
    }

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
    {
        const RunTotals totals = CollectTotals(bots);
        std::printf("Jitter (ms)     p50 %d, p95 %d, p99 %d, max %d  (arrival gap minus send gap; below ~5 ms is loop resolution)\n",
            totals.jitter.Percentile(0.5), totals.jitter.Percentile(0.95), totals.jitter.Percentile(0.99), totals.jitter.Max());
        std::printf("Loss bursts     %zu gaps, longest %d, 2 or more in a row %zu  (consecutive CarUpdates lost after send)\n",
            totals.lossBursts.GetCount(), totals.lossBursts.Max(), totals.lossBursts.CountAbove(1));
    }
    std::printf("CarUpdates     sent %llu, dropped by link %llu (%.1f%%), received %llu, lost after send %llu (%.1f%%), reordered %llu\n",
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

bool AppendRunCsv(const std::vector<std::unique_ptr<BotClient>>& bots, const BotOptions& options, uint32_t elapsedMs, bool passed)
{
    if (options.csvPath.empty()) return true;
    CreateParentFolder(options.csvPath);

    // 見出しは、ファイルが無いか空の時だけ書く（同じファイルに何回分も足していく）
    std::error_code error;
    const bool needsHeader = !std::filesystem::exists(options.csvPath, error) || std::filesystem::file_size(options.csvPath, error) == 0;

    std::ofstream file(options.csvPath, std::ios::app);
    if (!file)
    {
        std::printf("[Error] Could not open %s for writing.\n", options.csvPath.c_str());
        return false;
    }

    if (needsHeader)
    {
        file << "label,date,server,item_transport,bots,races,sim_loss,sim_delay_ms,sim_jitter_ms,elapsed_s,"
            "rtt_p50,rtt_p95,rtt_p99,rtt_max,age_p50,age_p95,age_p99,age_max,"
            "jitter_p50,jitter_p95,jitter_p99,jitter_max,"
            "sent,received,lost_after_send,loss_pct,loss_gaps,loss_burst_max,loss_gaps_2plus,reordered,"
            "item_claims,item_unanswered,item_mean,item_p50,item_p95,item_max,item_over_250,rudp_resend_pct,pass\n";
    }

    const RunTotals t = CollectTotals(bots);
    const bool isRudp = !bots.empty() && bots.front()->GetItemTransport() == ItemTransport::Rudp;
    const std::string label = options.label.empty() ? options.serverIp : options.label;

    char numbers[1024];
    std::snprintf(numbers, sizeof(numbers),
        "%d,%d,%.3f,%u,%u,%u,"
        "%d,%d,%d,%d,%d,%d,%d,%d,"
        "%d,%d,%d,%d,"
        "%llu,%llu,%llu,%.2f,%zu,%d,%zu,%llu,"
        "%d,%d,%.1f,%d,%d,%d,%zu,%.2f,%s",
        options.botCount, options.raceCount, options.lossRate, options.delayMs, options.jitterMs, elapsedMs / 1000,
        t.rtt.Percentile(0.5), t.rtt.Percentile(0.95), t.rtt.Percentile(0.99), t.rtt.Max(),
        t.age.Percentile(0.5), t.age.Percentile(0.95), t.age.Percentile(0.99), t.age.Max(),
        t.jitter.Percentile(0.5), t.jitter.Percentile(0.95), t.jitter.Percentile(0.99), t.jitter.Max(),
        static_cast<unsigned long long>(t.sent), static_cast<unsigned long long>(t.received),
        static_cast<unsigned long long>(t.missing), Percent(t.missing, t.received + t.missing),
        t.lossBursts.GetCount(), t.lossBursts.Max(), t.lossBursts.CountAbove(1),
        static_cast<unsigned long long>(t.reordered),
        t.itemClaims, t.itemUnanswered, t.itemResult.Mean(), t.itemResult.Percentile(0.5), t.itemResult.Percentile(0.95),
        t.itemResult.Max(), t.itemResult.CountAbove(250),
        isRudp ? Percent(t.reliableResends, t.reliableFirstSends) : 0.0,
        passed ? "yes" : "no");

    file << CsvText(label) << ',' << NowText() << ','
        << options.serverIp << ':' << options.serverPort << ','
        << (isRudp ? "RUDP" : "TCP") << ',' << numbers << '\n';

    std::printf("Wrote summary row to %s\n", options.csvPath.c_str());
    return static_cast<bool>(file);
}

bool WriteSamplesCsv(const std::vector<std::unique_ptr<BotClient>>& bots, const BotOptions& options)
{
    if (options.samplesPath.empty()) return true;
    CreateParentFolder(options.samplesPath);

    std::ofstream file(options.samplesPath, std::ios::trunc);
    if (!file)
    {
        std::printf("[Error] Could not open %s for writing.\n", options.samplesPath.c_str());
        return false;
    }

    // 時刻は、一番早い計測からの経過にする（NetworkClock の値そのものはグラフにしても読めない）
    uint32_t firstMs = 0;
    bool hasFirst = false;
    for (const auto& bot : bots)
    {
        for (const BotReport::Sample& s : bot->GetReport().samples)
        {
            if (!hasFirst || static_cast<int32_t>(s.localMs - firstMs) < 0) { firstMs = s.localMs; hasFirst = true; }
        }
    }

    const std::string label = CsvText(options.label.empty() ? options.serverIp : options.label);
    file << "label,bot,time_ms,kind,value\n";
    size_t count = 0;
    for (size_t i = 0; i < bots.size(); ++i)
    {
        for (const BotReport::Sample& s : bots[i]->GetReport().samples)
        {
            const char* kind = "unknown";
            switch (s.kind)
            {
            case 'r': kind = "rtt_ms"; break;
            case 'a': kind = "age_ms"; break;
            case 'j': kind = "jitter_ms"; break;
            case 'l': kind = "loss_burst"; break;
            default: break;
            }
            file << label << ',' << (i + 1) << ',' << (s.localMs - firstMs) << ',' << kind << ',' << s.value << '\n';
            ++count;
        }
    }

    std::printf("Wrote %zu samples to %s\n", count, options.samplesPath.c_str());
    return static_cast<bool>(file);
}
