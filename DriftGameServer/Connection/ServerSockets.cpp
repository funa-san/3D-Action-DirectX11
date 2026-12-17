#include "Connection/ServerSockets.h"

#include <iostream>

#ifdef _WIN32
#pragma comment(lib, "ws2_32.lib")

// Windows 固有の UDP エラー(WSAECONNRESET)を無効化するための制御コード
#ifndef SIO_UDP_CONNRESET
#define SIO_UDP_CONNRESET _WSAIOW(IOC_VENDOR, 12)
#endif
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
}

bool ServerSockets::Open(uint16_t port)
{
    if (!SocketPlatform::Startup()) return false;
    m_isStarted = true;

    return OpenUdp(port) && OpenTcpListen(port);
}

bool ServerSockets::OpenUdp(uint16_t port)
{
    m_udpSocket = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (m_udpSocket == INVALID_SOCKET)
    {
        std::cout << "[Fatal Error] Failed to create UDP socket. Error: " << SocketPlatform::LastError() << "\n";
        return false;
    }

    if (!SocketPlatform::SetNonBlocking(m_udpSocket))
    {
        std::cout << "[Fatal Error] Failed to set UDP socket to non-blocking. Error: " << SocketPlatform::LastError() << "\n";
        return false;
    }

#ifdef _WIN32
    // クライアント強制終了時に発生する Windows 特有のエラーを無効化する
    // （Linux は、つないでいない UDP ソケットにはこの知らせを返さないので要らない）
    BOOL newBehavior = FALSE;
    DWORD bytesReturned = 0;
    if (WSAIoctl(m_udpSocket, SIO_UDP_CONNRESET, &newBehavior, sizeof(newBehavior),
        nullptr, 0, &bytesReturned, nullptr, nullptr) == SOCKET_ERROR)
    {
        std::cout << "[Warning] Failed to disable SIO_UDP_CONNRESET. Error: " << SocketPlatform::LastError() << "\n";
    }
#endif

    const sockaddr_in address = MakeAnyAddress(port);
    if (bind(m_udpSocket, reinterpret_cast<const sockaddr*>(&address), sizeof(address)) == SOCKET_ERROR)
    {
        std::cout << "[Fatal Error] Failed to bind UDP port " << port << ". Error: " << SocketPlatform::LastError() << "\n";
        return false;
    }
    return true;
}

bool ServerSockets::OpenTcpListen(uint16_t port)
{
    m_tcpListenSocket = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (m_tcpListenSocket == INVALID_SOCKET)
    {
        std::cout << "[Fatal Error] Failed to create TCP socket. Error: " << SocketPlatform::LastError() << "\n";
        return false;
    }

#ifndef _WIN32
    // Linux は、閉じた直後のポートをしばらく使えない（TIME_WAIT）ので、サーバーを再起動するとすぐには開けない。
    // 待ち受けのポートを使い回せるようにする（Windows の SO_REUSEADDR は意味が違い、他のプロセスと奪い合えてしまうので付けない）
    int reuse = 1;
    setsockopt(m_tcpListenSocket, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));
#endif

    const sockaddr_in address = MakeAnyAddress(port);
    if (bind(m_tcpListenSocket, reinterpret_cast<const sockaddr*>(&address), sizeof(address)) == SOCKET_ERROR)
    {
        std::cout << "[Fatal Error] Failed to bind TCP port " << port << ". Error: " << SocketPlatform::LastError() << "\n";
        return false;
    }

    if (listen(m_tcpListenSocket, SOMAXCONN) == SOCKET_ERROR)
    {
        std::cout << "[Fatal Error] Failed to listen on TCP port " << port << ". Error: " << SocketPlatform::LastError() << "\n";
        return false;
    }
    return true;
}

void ServerSockets::Close()
{
    if (m_tcpListenSocket != INVALID_SOCKET)
    {
        SocketPlatform::Close(m_tcpListenSocket);
        m_tcpListenSocket = INVALID_SOCKET;
    }
    if (m_udpSocket != INVALID_SOCKET)
    {
        SocketPlatform::Close(m_udpSocket);
        m_udpSocket = INVALID_SOCKET;
    }
    if (m_isStarted)
    {
        SocketPlatform::Cleanup();
        m_isStarted = false;
    }
}

SOCKET ServerSockets::Accept(uint32_t& outPeerIpV4)
{
    sockaddr_in peerAddress = {};
    SocketPlatform::AddressLength peerLength = sizeof(peerAddress);

    const SOCKET clientSocket = accept(m_tcpListenSocket, reinterpret_cast<sockaddr*>(&peerAddress), &peerLength);
    if (clientSocket == INVALID_SOCKET) return INVALID_SOCKET;

    // 1クライアントの遅延でサーバー全体が止まらないよう非ブロッキングにする
    if (!SocketPlatform::SetNonBlocking(clientSocket))
    {
        SocketPlatform::Close(clientSocket);
        return INVALID_SOCKET;
    }

    // 小さなパケットを溜めずにすぐ送る
    int noDelay = 1;
    setsockopt(clientSocket, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char*>(&noDelay), sizeof(noDelay));

    // s_addr は Windows でも Linux でも使える名前（Windows の S_un.S_addr と同じ値）
    outPeerIpV4 = peerAddress.sin_addr.s_addr;
    return clientSocket;
}

ServerSockets::ReceiveResult ServerSockets::ReceiveDatagram(char* buffer, int capacity, int& outSize, sockaddr_in& outFrom)
{
    // recvfrom が書き換えるので、毎回まっさらにしてから渡す
    outFrom = {};
    SocketPlatform::AddressLength fromLength = sizeof(outFrom);

#ifdef _WIN32
    constexpr int RECEIVE_FLAGS = 0;
#else
    // Linux は、buffer に入りきらない UDP を黙って切り詰めて返す（Windows は WSAEMSGSIZE のエラーになる）。
    // MSG_TRUNC を付けると本当の大きさが返るので、それで大きすぎる1件を見分けて飛ばす
    constexpr int RECEIVE_FLAGS = MSG_TRUNC;
#endif

    const int received = static_cast<int>(recvfrom(m_udpSocket, buffer, capacity, RECEIVE_FLAGS,
        reinterpret_cast<sockaddr*>(&outFrom), &fromLength));
    if (received != SOCKET_ERROR)
    {
        if (received > capacity) return ReceiveResult::Skipped;
        outSize = received;
        return ReceiveResult::Received;
    }

    const int error = SocketPlatform::LastError();
    if (SocketPlatform::IsWouldBlock(error)) return ReceiveResult::Empty;

    // 1件分のエラーなので、後続は読み続ける
    if (SocketPlatform::IsPeerGone(error)) return ReceiveResult::Skipped;
#ifdef _WIN32
    if (error == WSAEMSGSIZE) return ReceiveResult::Skipped;
#endif

    std::cout << "[UDP] recvfrom failed. Error: " << error << "\n";
    return ReceiveResult::Failed;
}

void ServerSockets::SendDatagram(const void* data, int size, const sockaddr_in& to)
{
    sendto(m_udpSocket, static_cast<const char*>(data), size, 0, reinterpret_cast<const sockaddr*>(&to), sizeof(to));
}
