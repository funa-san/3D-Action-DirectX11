/**
 * @file main.cpp
 * @brief 画面を持たないクライアント（bot）で、サーバーと通信の流れを通しで試す
 * @details
 * 使い方の例:
 *   DriftBot.exe                                   4人で3レース
 *   DriftBot.exe --races 20 --lap 20000            短いコースで20レース（長く回して、落ちないかを見る）
 *   DriftBot.exe --loss 0.1 --delay 150 --jitter 50  悪い回線でも全員が完走し、結果が食い違わないか
 * 全員が完走して結果が一致すれば 0、それ以外は 1 で終わる（バッチや CI から合否を判定できる）
 */
#include "BotClient.h"
#include "BotOptions.h"
#include "Measurement/BotSummary.h"
#include "Engine/Platform/NetworkClock.h"

#include <Windows.h>
#include <timeapi.h>

#include <atomic>
#include <iostream>
#include <memory>
#include <vector>

#pragma comment(lib, "winmm.lib")

namespace
{
    /// @brief bot を1人ずつ入れる間隔（同時に入れると、どれがホストになるかが毎回変わる）
    constexpr uint32_t JOIN_INTERVAL_MS = 300;

    /// @brief ループの待ち時間（ゲームの1フレームより細かく回して、送る間隔のずれを小さくする）
    constexpr DWORD LOOP_SLEEP_MS = 5;

    std::atomic<bool> g_isInterrupted = false;

    /// @brief Ctrl+C で止めた時も、そこまでの結果を表示してから終わる
    BOOL WINAPI OnConsoleCtrl(DWORD type)
    {
        if (type != CTRL_C_EVENT && type != CTRL_BREAK_EVENT) return FALSE;
        g_isInterrupted = true;
        return TRUE;
    }

    bool IsEveryoneFinished(const std::vector<std::unique_ptr<BotClient>>& bots)
    {
        for (const auto& bot : bots)
        {
            if (!bot->IsFinished()) return false;
        }
        return true;
    }
}

int main(int argc, char* argv[])
{
    std::string error;
    const std::optional<BotOptions> parsed = BotOptions::Parse(argc, argv, error);
    if (!parsed)
    {
        if (error.empty()) return 0; // --help

        std::cout << "[Error] " << error << "\n\n";
        BotOptions::PrintUsage();
        return 2;
    }
    const BotOptions& options = *parsed;

    // Sleep の精度を 1ms にする（既定の約 15.6ms だと、座標を送る間隔がばらつく）
    timeBeginPeriod(1);
    SetConsoleCtrlHandler(OnConsoleCtrl, TRUE);

    std::cout << "[DriftBot] " << options.botCount << " bot(s), " << options.raceCount << " race(s) each, server "
        << options.serverIp << ":" << options.serverPort << "\n";

    std::vector<std::unique_ptr<BotClient>> bots;
    const uint32_t startMs = NetworkClock::NowMs();
    uint32_t nextJoinMs = startMs;

    while (true)
    {
        const uint32_t nowMs = NetworkClock::NowMs();

        if (bots.size() < static_cast<size_t>(options.botCount) && static_cast<int32_t>(nowMs - nextJoinMs) >= 0)
        {
            auto bot = std::make_unique<BotClient>(static_cast<int>(bots.size()), options);
            bot->Start();
            bots.push_back(std::move(bot));
            nextJoinMs = nowMs + JOIN_INTERVAL_MS;
        }

        for (const auto& bot : bots) bot->Update(nowMs);

        if (bots.size() == static_cast<size_t>(options.botCount) && IsEveryoneFinished(bots)) break;

        if (g_isInterrupted)
        {
            for (const auto& bot : bots) bot->Abort("interrupted");
            break;
        }
        if (nowMs - startMs > options.timeoutSec * 1000u)
        {
            for (const auto& bot : bots) bot->Abort("timed out");
            break;
        }

        Sleep(LOOP_SLEEP_MS);
    }

    timeEndPeriod(1);

    const uint32_t elapsedMs = NetworkClock::NowMs() - startMs;
    const bool passed = PrintSummary(bots, options, elapsedMs);

    // CSV に書けなくても合否は変えない（計測の結果と、記録できたかは別のこと）。書けなかった時はエラーが表示される
    AppendRunCsv(bots, options, elapsedMs, passed);
    WriteSamplesCsv(bots, options);
    return passed ? 0 : 1;
}
