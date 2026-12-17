#include "BotOptions.h"

#include <charconv>
#include <iostream>
#include <string_view>

namespace
{
    /**
     * @brief 文字列全体が1つの数として読めた時だけ値を返す（サーバーの main.cpp と同じ決まり）
     * @details "50000abc" のように後ろに余計な文字があるものや、型に入りきらない数は認めない
     */
    template <typename T>
    std::optional<T> ParseWhole(std::string_view text, int base = 10)
    {
        T value{};
        const char* last = text.data() + text.size();
        const auto [end, error] = std::from_chars(text.data(), last, value, base);
        if (error != std::errc{} || end != last) return std::nullopt;
        return value;
    }

    /// @brief 小数を読む
    std::optional<float> ParseFloat(std::string_view text)
    {
        float value = 0.0f;
        const char* last = text.data() + text.size();
        const auto [end, error] = std::from_chars(text.data(), last, value);
        if (error != std::errc{} || end != last) return std::nullopt;
        return value;
    }

    /**
     * @brief 値が範囲内なら書き込む
     * @return 読めて範囲内なら true
     */
    template <typename T>
    bool Assign(std::optional<T> value, T min, T max, T& out)
    {
        if (!value || *value < min || *value > max) return false;
        out = *value;
        return true;
    }
}

std::optional<BotOptions> BotOptions::Parse(int argc, char* argv[], std::string& outError)
{
    BotOptions options;

    for (int i = 1; i < argc; ++i)
    {
        const std::string_view name = argv[i];
        if (name == "--help" || name == "-h")
        {
            PrintUsage();
            return std::nullopt;
        }

        if (i + 1 >= argc)
        {
            outError = "Missing value for " + std::string(name) + ".";
            return std::nullopt;
        }
        const std::string_view value = argv[++i];

        bool ok = false;
        if (name == "--ip")            { options.serverIp = std::string(value); ok = !value.empty(); }
        else if (name == "--port")     ok = Assign(ParseWhole<uint16_t>(value), uint16_t{ 1 }, uint16_t{ 65535 }, options.serverPort);
        else if (name == "--bots")     ok = Assign(ParseWhole<int>(value), 1, MAX_BOTS, options.botCount);
        else if (name == "--races")    ok = Assign(ParseWhole<int>(value), 1, 1000, options.raceCount);
        else if (name == "--speed")    ok = Assign(ParseFloat(value), 100.0f, 3450.0f, options.speedPerSec);
        else if (name == "--lap")      ok = Assign(ParseFloat(value), 1000.0f, 1'000'000.0f, options.lapLength);
        else if (name == "--send-hz")  ok = Assign(ParseFloat(value), 1.0f, 60.0f, options.sendRateHz);
        else if (name == "--loss")     ok = Assign(ParseFloat(value), 0.0f, 0.9f, options.lossRate);
        else if (name == "--delay")    ok = Assign(ParseWhole<uint32_t>(value), 0u, 2000u, options.delayMs);
        else if (name == "--jitter")   ok = Assign(ParseWhole<uint32_t>(value), 0u, 1000u, options.jitterMs);
        else if (name == "--timeout")  ok = Assign(ParseWhole<uint32_t>(value), 10u, 86400u, options.timeoutSec);
        else if (name == "--label")    { options.label = std::string(value); ok = !value.empty(); }
        else if (name == "--csv")      { options.csvPath = std::string(value); ok = !value.empty(); }
        else if (name == "--samples")  { options.samplesPath = std::string(value); ok = !value.empty(); }
        else if (name == "--room")
        {
            // 人が読む番号（1 から）で受け取り、パケットの番号（0 から）に直す
            int roomNumber = 0;
            ok = Assign(ParseWhole<int>(value), 1, MAX_ROOMS, roomNumber);
            if (ok) options.roomId = static_cast<uint8_t>(roomNumber - 1);
        }
        else if (name == "--hash")
        {
            // クライアントのコンソールに出る "Car settings hash"（16進数8桁。先頭の 0x はあってもよい）
            std::string_view hex = value;
            if (hex.starts_with("0x") || hex.starts_with("0X")) hex.remove_prefix(2);
            ok = Assign(ParseWhole<uint32_t>(hex, 16), 0u, 0xFFFFFFFFu, options.carParamsHash);
        }
        else
        {
            outError = "Unknown option " + std::string(name) + ".";
            return std::nullopt;
        }

        if (!ok)
        {
            outError = "Invalid value \"" + std::string(value) + "\" for " + std::string(name) + ".";
            return std::nullopt;
        }
    }
    return options;
}

void BotOptions::PrintUsage()
{
    std::cout <<
        "DriftBot - headless clients for load and soak testing of DriftGameServer\n"
        "\n"
        "Usage: DriftBot.exe [options]\n"
        "  --ip <address>     Server IPv4 address           (default 127.0.0.1)\n"
        "  --port <n>         Server port                   (default 50000)\n"
        "  --bots <1-4>       Number of bots                (default 4)\n"
        "  --races <n>        Races per bot                 (default 3)\n"
        "  --hash <hex>       Car settings hash for Join    (default 00000000)\n"
        "  --room <1-4>       Room to enter                 (default: any, the server picks)\n"
        "  --speed <u/s>      Driving speed                 (default 3000)\n"
        "  --lap <units>      Lap length                    (default 82000)\n"
        "  --send-hz <n>      CarUpdate send rate           (default 20)\n"
        "  --loss <0-0.9>     Drop this ratio of sent CarUpdates\n"
        "  --delay <ms>       Delay sent CarUpdates\n"
        "  --jitter <ms>      Random extra delay (0 to this value)\n"
        "  --timeout <sec>    Give up after this time       (default 900)\n"
        "  --label <text>     Name of this run, written to the CSV files\n"
        "  --csv <path>       Append one summary row per run to this CSV\n"
        "  --samples <path>   Write every RTT / age / jitter / loss sample with its time to this CSV\n"
        "\n"
        "Exit code: 0 if every bot finished every race and all bots received the same results.\n";
}
