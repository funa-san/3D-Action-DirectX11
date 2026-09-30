/**
 * @file main.cpp
 * @brief 専用サーバー（Dedicated Server）のエントリーポイント
 */
#include "GameServer.h"

#include <cstdint>
#include <cstdlib>
#include <iostream>

int main(int argc, char* argv[])
{
    // ポートは起動時の引数で変えられる
    // 変えた時は、クライアントの Asset/Config/network.json の serverPort も合わせる
    constexpr uint16_t DEFAULT_PORT = 50000;

    uint16_t port = DEFAULT_PORT;
    if (argc >= 2)
    {
        const long requested = std::strtol(argv[1], nullptr, 10);
        if (requested > 0 && requested <= 65535)
        {
            port = static_cast<uint16_t>(requested);
        }
        else
        {
            std::cout << "[Warning] Invalid port \"" << argv[1] << "\". Using " << DEFAULT_PORT << ".\n";
        }
    }

    GameServer server;
    if (!server.Init(port))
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