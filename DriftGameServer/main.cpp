/**
 * @file main.cpp
 * @brief 専用サーバー（Dedicated Server）のエントリーポイント
 * @details
 * 起動の仕方: DriftGameServer.exe [ポート] [公式の車の性能のハッシュ] [アイテムの知らせの送り方 rudp / tcp] [course]
 * 例: DriftGameServer.exe 50000 49F39FD3（49F39FD3 は 2026-12-07 時点の car_physics.json の値）
 * - アイテムの知らせはふだん RUDP。TCP と比べる時だけ 3つ目に tcp を付ける（入室した全員がサーバーに従う。RUDP_DESIGN.md）
 * - 4つ目に course を付けると、コースを本当に走った人だけを完走と認める（Shared/CourseRules.h のチェックポイント）。
 *   例: DriftGameServer.exe 50000 49F39FD3 rudp course
 *   DriftBot は本物のコースではなく円を走るので、bot で測る時は付けない（付けると完走と認められない）
 * - ポートを変えた時は、クライアントの Asset/Config/network.json の serverPort も合わせる
 * - ハッシュは car_physics.json から作った値（16進数8桁。クライアントのコンソールに「Car settings hash」として出る）。
 *   最初に入る人も含めて、全員がこの値と同じでなければ入れない。
 *   省くと、公式の性能（Shared/CarPhysicsCore.h の OFFICIAL_CAR_PARAMS）のハッシュを使う。
 *   any を渡すと、最初に入った人の値がその部屋の基準になる（車の性能を調整しながら試す時用）
 */
#include "GameServer.h"
#include "CarPhysicsCore.h"

#include <charconv>
#include <cstdint>
#include <iostream>
#include <optional>
#include <string_view>

namespace
{
    constexpr uint16_t DEFAULT_PORT = 50000;

    /**
     * @brief 文字列全体が1つの数として読めた時だけ値を返す
     * @details "50000abc" のように後ろに余計な文字があるものや、型に入りきらない数は認めない
     * @param text 読む文字列
     * @param base 何進数か
     */
    template <typename T>
    std::optional<T> ParseWhole(std::string_view text, int base)
    {
        T value{};
        const char* last = text.data() + text.size();
        const auto [end, error] = std::from_chars(text.data(), last, value, base);
        if (error != std::errc{} || end != last) return std::nullopt;
        return value;
    }

    /// @brief ポート番号（1〜65535）を読む。読めなければ空
    std::optional<uint16_t> ParsePort(std::string_view text)
    {
        const std::optional<uint16_t> port = ParseWhole<uint16_t>(text, 10);
        if (!port || *port == 0) return std::nullopt;
        return port;
    }

    /// @brief 車の性能のハッシュ（16進数。先頭の 0x はあってもよい）を読む。読めなければ空
    std::optional<uint32_t> ParseHash(std::string_view text)
    {
        if (text.starts_with("0x") || text.starts_with("0X")) text.remove_prefix(2);
        return ParseWhole<uint32_t>(text, 16);
    }
}

int main(int argc, char* argv[])
{
    uint16_t port = DEFAULT_PORT;
    if (argc >= 2)
    {
        if (const std::optional<uint16_t> requested = ParsePort(argv[1]))
        {
            port = *requested;
        }
        else
        {
            std::cout << "[Warning] Invalid port \"" << argv[1] << "\". Using " << DEFAULT_PORT << ".\n";
        }
    }

    // 省いた時は公式の性能のハッシュ（引数を付け忘れても、改造した性能の人が基準にならないように）
    // 読めない値を無視して起動すると、公式の値で守ったつもりで守られていない状態になるので、起動しない
    std::optional<uint32_t> officialCarParamsHash = CarPhysicsCore::HashParams(OFFICIAL_CAR_PARAMS);
    if (argc >= 3 && std::string_view(argv[2]) == "any")
    {
        officialCarParamsHash = std::nullopt;
    }
    else if (argc >= 3)
    {
        officialCarParamsHash = ParseHash(argv[2]);
        if (!officialCarParamsHash)
        {
            std::cout << "[Fatal Error] Invalid car settings hash \"" << argv[2]
                << "\". Use the 8 hex digits the client prints as \"Car settings hash\", or any.\n";
            return 1;
        }
    }

    // 比べるための設定なので、読めない値は黙ってふだんの方にせず、起動しない（比べたつもりで比べていない、を防ぐ）
    ItemTransport itemTransport = ItemTransport::Rudp;
    if (argc >= 4)
    {
        const std::string_view text = argv[3];
        if (text == "tcp")       itemTransport = ItemTransport::Tcp;
        else if (text != "rudp")
        {
            std::cout << "[Fatal Error] Invalid item transport \"" << argv[3] << "\". Use rudp or tcp.\n";
            return 1;
        }
    }

    bool checksCourse = false;
    if (argc >= 5)
    {
        if (std::string_view(argv[4]) != "course")
        {
            std::cout << "[Fatal Error] Invalid option \"" << argv[4] << "\". Use course or leave it out.\n";
            return 1;
        }
        checksCourse = true;
    }

    GameServer server;
    if (!server.Init(port, officialCarParamsHash, itemTransport, checksCourse))
    {
        std::cout << "[Fatal Error] Failed to start the server. Port " << port
            << " might be in use by another application.\n";

        // 失敗したことを、起動したバッチやツールにも分かるように 0 以外で終わる
        return 1;
    }

    // プロセスが終了するまで無限ループで稼働し続ける
    server.Run();
    return 0;
}