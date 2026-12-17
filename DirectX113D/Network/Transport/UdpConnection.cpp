#include "Network/Transport/UdpConnection.h"
#include <iostream>

UdpConnection::UdpConnection() : m_socket(INVALID_SOCKET), m_isInitialized(false), m_outSequence(0)
{
}

UdpConnection::~UdpConnection()
{
    Release();
}

bool UdpConnection::Init(const std::string& serverIp, uint16_t serverPort)
{
    // 前回のソケットが残っていれば閉じてから作り直す
    Release();

    if (!m_winsock.Startup()) return false;

    m_socket = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (m_socket == INVALID_SOCKET)
    {
        Release();
        return false;
    }

    sockaddr_in serverAddr = {};
    serverAddr.sin_family = AF_INET;
    serverAddr.sin_port = htons(serverPort);
    if (inet_pton(AF_INET, serverIp.c_str(), &serverAddr.sin_addr) != 1)
    {
        std::cout << "[UDP Error] Invalid server IP address: " << serverIp << std::endl;
        Release();
        return false;
    }

    // UDPでも connect しておく
    // ・サーバー以外から届いたデータをOSが捨ててくれる（なりすまし対策）
    // ・送信のたびに宛先を変換しなくて済む
    if (connect(m_socket, reinterpret_cast<sockaddr*>(&serverAddr), sizeof(serverAddr)) == SOCKET_ERROR)
    {
        Release();
        return false;
    }

    // ゲームループを止めないよう非ブロッキングにする
    u_long nonBlockingMode = 1;
    if (ioctlsocket(m_socket, FIONBIO, &nonBlockingMode) != 0)
    {
        Release();
        return false;
    }

    m_isInitialized = true;
    return true;
}

void UdpConnection::Release()
{
    if (m_socket != INVALID_SOCKET)
    {
        closesocket(m_socket);
        m_socket = INVALID_SOCKET;
    }

    m_isInitialized = false;

    // トークンは入室ごとに変わるので、前回のものは捨てる
    m_sessionToken = NO_SESSION_TOKEN;
    m_corruptNextToken = false;

    // どの失敗経路を通っても、Startupした分だけ必ずCleanupされる
    m_winsock.Shutdown();
}

bool UdpConnection::SendBytesWithToken(std::vector<char> bytes)
{
    if (!m_isInitialized || bytes.size() < UDP_SESSION_TOKEN_OFFSET + sizeof(m_sessionToken)) return false;

    // UDPは送信元を偽れるので、入室時にTCPで本人にだけ渡されたトークンを載せる（固定の大きさのパケットと同じ位置）
    std::memcpy(bytes.data() + UDP_SESSION_TOKEN_OFFSET, &m_sessionToken, sizeof(m_sessionToken));

    const int result = send(m_socket, bytes.data(), static_cast<int>(bytes.size()), 0);
    return result != SOCKET_ERROR;
}

void UdpConnection::ReceivePackets(ReceivedPackets& out)
{
    if (!m_isInitialized) return;

    char buffer[MAX_DATAGRAM_SIZE];

    // 1フレームで処理する数に上限を設け、大量に届いてもゲームループを止めない
    for (int i = 0; i < MAX_DATAGRAMS_PER_FRAME; ++i)
    {
        // connect 済みなので、サーバーからのデータしか届かない
        const int bytesReceived = recv(m_socket, buffer, sizeof(buffer), 0);

        if (bytesReceived == SOCKET_ERROR)
        {
            const int error = WSAGetLastError();

            // データが無いだけ
            if (error == WSAEWOULDBLOCK) break;

            // 1件分の通知なので読み続ける
            if (error == WSAECONNRESET || error == WSAEMSGSIZE) continue;

            std::cout << "[UDP Error] recv failed. Error: " << error << std::endl;
            break;
        }

        // 帯域の計測用に、捨てるものも含めて届いたバイト数をすべて数える
        out.datagramCount++;
        out.receivedBytes += static_cast<size_t>(bytesReceived);
        DispatchDatagram(buffer, static_cast<size_t>(bytesReceived), out);
    }
}

void UdpConnection::DispatchDatagram(const char* data, size_t size, ReceivedPackets& out)
{
    // UDPは誰でも任意のバイト列を送れるため、まずヘッダー分の長さを確かめてから読む
    PacketHeader header;
    if (!TryParsePacket(data, size, header)) return;

    // 宣言サイズと実際に届いたバイト数が違うものは、壊れているか偽装なので捨てる
    if (header.packetSize != static_cast<size_t>(size))
    {
        m_malformedPackets++;
        return;
    }

    switch (header.type)
    {
    case PacketType::CarUpdate:
    {
        // 新旧の判定はここではしない（反映する直前に、その車の最新の連番と比べる）
        PacketCarUpdate packet;
        if (TryParsePacket(data, size, packet))
        {
            out.carUpdates.push_back(packet);
        }
        break;
    }

    case PacketType::Ping:
    {
        PacketPing ping;
        if (TryParsePacket(data, size, ping))
        {
            out.pings.push_back(ping);
        }
        break;
    }

    case PacketType::Reliable:
    {
        // 長さ・フラグ・中の知らせの長さが合うものだけ渡す（番号と確認は ServerConnection が見る）
        PacketReliable head;
        size_t payloadOffset = 0;
        size_t payloadSize = 0;
        if (ParseReliablePacket(data, size, head, payloadOffset, payloadSize))
        {
            out.reliable.emplace_back(data, data + size);
        }
        else
        {
            m_malformedPackets++;
        }
        break;
    }

    default:
        // 未知の種別は無視する（新しいパケットが増えても古いクライアントが壊れないように）
        break;
    }
}

void ReceivedPackets::Clear()
{
    carUpdates.clear();
    pings.clear();
    reliable.clear();
    datagramCount = 0;
    receivedBytes = 0;
}
