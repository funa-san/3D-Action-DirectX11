/**
 * @file main.cpp
 * @brief 専用サーバー（Dedicated Server）のエントリーポイント
 */
#include "GameServer.h"
#include <iostream>

int main()
{
    GameServer server;

    // サーバーの初期化（ポート50000でTCP/UDP共に待ち受け）
    if (server.Init(50000))
    {
        // プロセスが終了するまで無限ループで稼働し続ける
        server.Run();
    }
    else
    {
        std::cout << "[Fatal Error] Failed to start the server. Port might be in use by another application.\n";
    }

    return 0;
}