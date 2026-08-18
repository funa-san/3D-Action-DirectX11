/**
 * @file TcpNetworkManager.h
 * @brief ロビー画面などのTCPを管理するクラス
 * @details
 * マッチングや準備完了など、絶対にパケットの欠落や順序逆転が許されない通信を担当します。
 * TCP特有のストリーム特性を吸収するため、
 * 内部に独自の受信バッファを持ち、ヘッダーのサイズ情報に基づく確実なフレーミングを行います。
 */
#pragma once
#include <winsock2.h>
#include <ws2tcpip.h>
#include <string>
#include <iostream>
#include <vector>

#pragma comment(lib, "ws2_32.lib")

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
     * @details ゲームループを停止させないため、select関数を用いたノンブロッキング接続を行います。
     * @param ip サーバーのIPアドレス
     * @param port サーバーのTCPポート
     * @return 接続成功でtrue
     */
    bool Connect(const std::string& ip, uint16_t port);

    /**
     * @brief TCP接続を切断し、ソケットと受信バッファを解放する
     */
    void Disconnect();

    /**
     * @brief TCPでパケット構造体を送信する
     * @tparam T 送信するパケットの型
     * @param packet 送信するパケットの実体
     * @return 送信成功でtrue
     */
    template <typename T>
    bool SendPacket(const T& packet)
    {
        if (!m_isConnected || m_socket == INVALID_SOCKET) return false;

        static_assert(std::is_trivially_copyable<T>::value, "Only trivially copyable types can be sent over network.");

        int result = send(m_socket, reinterpret_cast<const char*>(&packet), sizeof(T), 0);

        if (result == SOCKET_ERROR)
        {
            std::cout << "[TCP Error] Failed to send packet." << std::endl;
            return false;
        }
        return true;
    }

    /**
     * @brief バッファに溜まったTCPストリームから、サイズ分が完全に届いたパケットのみを切り出して返す
     * @details パケットが部分的にしか届いていない場合はバッファに残し、次フレームへ持ち越します。
     * @return 完全に組み立てられたパケットバイナリデータのリスト
     */
    std::vector<std::vector<char>> ReceivePackets();

    bool IsConnected() const { return m_isConnected; }
};