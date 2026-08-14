#pragma once
#include <winsock2.h>
#include <ws2tcpip.h>
#include <string>
#include <iostream>
#include <vector>

// Windowsの通信ライブラリをリンクする
#pragma comment(lib, "ws2_32.lib")

/**
 * @class TcpNetworkManager
 * @brief ロビー画面などの高信頼性通信（TCP）を管理するクラス
 * @details
 * マッチングや「準備完了」など、絶対に欠落してはならない通信を担当します。
 * TCPのストリーム特性（データが分割・結合して届く仕様）を吸収するため、
 * 内部に受信バッファを持ち、フレーミング処理を行って完全なパケットのみを返します。
 */
class TcpNetworkManager
{
private:
    SOCKET m_socket;
    bool m_isConnected;

    // TCPストリームで中途半端に届いたデータを貯めておくための内部バッファ
    std::vector<char> m_recvBuffer;

public:
    TcpNetworkManager();
    ~TcpNetworkManager();

    /**
     * @brief サーバーへTCP接続を行う
     * @param ip サーバーのIPアドレス
     * @param port サーバーのTCPポート
     * @return 接続成功でtrue
     */
    bool Connect(const std::string& ip, uint16_t port);

    /**
     * @brief TCP接続を切断し、リソースを解放する
     */
    void Disconnect();

    /**
     * @brief TCPでパケットを送信する
     */
    template <typename T>
    bool SendPacket(const T& packet)
    {
        if (!m_isConnected || m_socket == INVALID_SOCKET) return false;

        // 型安全の担保
        static_assert(std::is_trivially_copyable<T>::value, "Only trivially copyable types can be sent over network.");

        // TCP通信でデータを送信する
        int result = send(m_socket, reinterpret_cast<const char*>(&packet), sizeof(T), 0);

        if (result == SOCKET_ERROR)
        {
            std::cout << "[TCP Error] Failed to send packet." << std::endl;
            return false;
        }
        return true;
    }

    /**
     * @brief TCPでデータを受信し、完全に組み立てられたパケット群を返す（ノンブロッキング）
     * @return 完成したパケットバイナリのリスト
     */
    std::vector<std::vector<char>> ReceivePackets();

    /**
     * @brief サーバーに接続済みかどうかを取得する
     */
    bool IsConnected() const { return m_isConnected; }
};