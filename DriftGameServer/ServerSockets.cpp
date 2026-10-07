#include "ServerSockets.h"

#include <iostream>

#pragma comment(lib, "ws2_32.lib")

// Windows 固有の UDP エラー(WSAECONNRESET)を無効化するための制御コード
#ifndef SIO_UDP_CONNRESET
#define SIO_UDP_CONNRESET _WSAIOW(IOC_VENDOR, 12)
#endif

namespace
{
    /// @brief 全部の IPv4 アドレスで、指定したポートを待ち受けるための宛先
    sockaddr_in MakeAnyAddress(uint16_t port)
    {
        sockaddr_in address = {};
        address.sin_family = AF_INET;
        address.sin_port = htons(port);
        address.sin_addr.s_addr = htonl(INADDR_ANY);
        return address;
    }

    /// @brief ソケットを非ブロッキングにする（届いていない時に待たずに戻る）
    bool SetNonBlocking(SOCKET target)
    {
        u_long nonBlockingMode = 1;
        return ioctlsocket(target, FIONBIO, &nonBlockingMode) == 0;
    }
}

bool ServerSockets::Open(uint16_t port)
{
    WSADATA wsaData;
    if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0) return false;
    m_isWinsockStarted = true;

    return OpenUdp(port) && OpenTcpListen(port);
}

bool ServerSockets::OpenUdp(uint16_t port)
{
    m_udpSocket = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (m_udpSocket == INVALID_SOCKET)
    {
        std::cout << "[Fatal Error] Failed to create UDP socket. Error: " << WSAGetLastError() << "\n";
        return false;
    }

    if (!SetNonBlocking(m_udpSocket))
    {
        std::cout << "[Fatal Error] Failed to set UDP socket to non-blocking. Error: " << WSAGetLastError() << "\n";
        return false;
    }

    // クライアント強制終了時に発生する Windows 特有のエラーを無効化する
    BOOL newBehavior = FALSE;
    DWORD bytesReturned = 0;
    if (WSAIoctl(m_udpSocket, SIO_UDP_CONNRESET, &newBehavior, sizeof(newBehavior),
        nullptr, 0, &bytesReturned, nullptr, nullptr) == SOCKET_ERROR)
    {
        std::cout << "[Warning] Failed to disable SIO_UDP_CONNRESET. Error: " << WSAGetLastError() << "\n";
    }

    const sockaddr_in address = MakeAnyAddress(port);
    if (bind(m_udpSocket, reinterpret_cast<const sockaddr*>(&address), sizeof(address)) == SOCKET_ERROR)
    {
        std::cout << "[Fatal Error] Failed to bind UDP port " << port << ". Error: " << WSAGetLastError() << "\n";
        return false;
    }
    return true;
}

bool ServerSockets::OpenTcpListen(uint16_t port)
{
    m_tcpListenSocket = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (m_tcpListenSocket == INVALID_SOCKET)
    {
        std::cout << "[Fatal Error] Failed to create TCP socket. Error: " << WSAGetLastError() << "\n";
        return false;
    }

    const sockaddr_in address = MakeAnyAddress(port);
    if (bind(m_tcpListenSocket, reinterpret_cast<const sockaddr*>(&address), sizeof(address)) == SOCKET_ERROR)
    {
        std::cout << "[Fatal Error] Failed to bind TCP port " << port << ". Error: " << WSAGetLastError() << "\n";
        return false;
    }

    if (listen(m_tcpListenSocket, SOMAXCONN) == SOCKET_ERROR)
    {
        std::cout << "[Fatal Error] Failed to listen on TCP port " << port << ". Error: " << WSAGetLastError() << "\n";
        return false;
    }
    return true;
}

void ServerSockets::Close()
{
    if (m_tcpListenSocket != INVALID_SOCKET)
    {
        closesocket(m_tcpListenSocket);
        m_tcpListenSocket = INVALID_SOCKET;
    }
    if (m_udpSocket != INVALID_SOCKET)
    {
        closesocket(m_udpSocket);
        m_udpSocket = INVALID_SOCKET;
    }
    if (m_isWinsockStarted)
    {
        WSACleanup();
        m_isWinsockStarted = false;
    }
}

SOCKET ServerSockets::Accept(uint32_t& outPeerIpV4)
{
    sockaddr_in peerAddress = {};
    int peerLength = sizeof(peerAddress);

    const SOCKET clientSocket = accept(m_tcpListenSocket, reinterpret_cast<sockaddr*>(&peerAddress), &peerLength);
    if (clientSocket == INVALID_SOCKET) return INVALID_SOCKET;

    // 1クライアントの遅延でサーバー全体が止まらないよう非ブロッキングにする
    if (!SetNonBlocking(clientSocket))
    {
        closesocket(clientSocket);
        return INVALID_SOCKET;
    }

    // 小さなパケットを溜めずにすぐ送る
    BOOL noDelay = TRUE;
    setsockopt(clientSocket, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char*>(&noDelay), sizeof(noDelay));

    outPeerIpV4 = peerAddress.sin_addr.S_un.S_addr;
    return clientSocket;
}

ServerSockets::ReceiveResult ServerSockets::ReceiveDatagram(char* buffer, int capacity, int& outSize, sockaddr_in& outFrom)
{
    // recvfrom が書き換えるので、毎回まっさらにしてから渡す
    outFrom = {};
    int fromLength = sizeof(outFrom);

    const int received = recvfrom(m_udpSocket, buffer, capacity, 0, reinterpret_cast<sockaddr*>(&outFrom), &fromLength);
    if (received != SOCKET_ERROR)
    {
        outSize = received;
        return ReceiveResult::Received;
    }

    const int error = WSAGetLastError();
    if (error == WSAEWOULDBLOCK) return ReceiveResult::Empty;

    // 1件分のエラーなので、後続は読み続ける
    if (error == WSAECONNRESET || error == WSAEMSGSIZE) return ReceiveResult::Skipped;

    std::cout << "[UDP] recvfrom failed. Error: " << error << "\n";
    return ReceiveResult::Failed;
}

void ServerSockets::SendDatagram(const void* data, int size, const sockaddr_in& to)
{
    sendto(m_udpSocket, static_cast<const char*>(data), size, 0, reinterpret_cast<const sockaddr*>(&to), sizeof(to));
}