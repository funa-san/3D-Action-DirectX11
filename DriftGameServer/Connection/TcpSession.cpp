#include "Connection/TcpSession.h"

#include <string>

TcpSession::TcpSession(SOCKET sock, uint32_t peerIpV4, uint64_t nowMs)
    : m_socket(sock)
    , m_peerIpV4(peerIpV4)
    , m_connectedMs(nowMs)
    , m_lastRecvMs(nowMs)
{
    // 再確保を防ぐため、事前に領域を確保しておく
    m_recvBuffer.reserve(4096);
    m_sendBuffer.reserve(1024);
}

TcpSession::~TcpSession()
{
    // 入室拒否の理由などを届けるため、送り残しを送ってから閉じる
    FlushSend();
    SocketPlatform::ShutdownSend(m_socket);
    SocketPlatform::Close(m_socket);
}

void TcpSession::Join(uint8_t id, uint32_t sessionToken, uint32_t carParamsHash)
{
    m_id = id;
    m_sessionToken = sessionToken;
    m_carParamsHash = carParamsHash;
    m_isJoined = true;
}

void TcpSession::ReceiveAvailable(uint64_t nowMs)
{
    char buffer[MAX_PACKET_SIZE];

    // 受信バッファが空になるまで読み切る
    while (true)
    {
        const int received = static_cast<int>(recv(m_socket, buffer, sizeof(buffer), 0));

        if (received > 0)
        {
            AppendData(buffer, received);
            Touch(nowMs);
            continue;
        }

        if (received == 0) throw std::runtime_error("Connection closed by peer.");

        const int error = SocketPlatform::LastError();
        if (SocketPlatform::IsWouldBlock(error)) break;

        throw std::runtime_error("recv failed. Error: " + std::to_string(error));
    }
}

void TcpSession::AppendData(const char* data, int size)
{
    if (m_recvBuffer.size() + size > MAX_RECV_BUFFER_SIZE)
    {
        throw std::runtime_error("Receive buffer overflow.");
    }
    m_recvBuffer.insert(m_recvBuffer.end(), data, data + size);
}

std::vector<std::vector<char>> TcpSession::ExtractPackets()
{
    std::vector<std::vector<char>> packets;
    size_t readOffset = 0;

    while (m_recvBuffer.size() - readOffset >= sizeof(PacketHeader))
    {
        PacketHeader header;
        TryParsePacket(m_recvBuffer.data() + readOffset, m_recvBuffer.size() - readOffset, header);

        // ヘッダーの改ざんや破損を検知
        if (header.packetSize < sizeof(PacketHeader) || header.packetSize > MAX_PACKET_SIZE)
        {
            throw std::runtime_error("Invalid packet size.");
        }

        // 最後まで届いていなければ次回へ持ち越す
        if (m_recvBuffer.size() - readOffset < header.packetSize) break;

        const auto begin = m_recvBuffer.begin() + readOffset;
        packets.emplace_back(begin, begin + header.packetSize);
        readOffset += header.packetSize;
    }

    // 読み終えた分を1回でまとめて削除する
    if (readOffset > 0)
    {
        m_recvBuffer.erase(m_recvBuffer.begin(), m_recvBuffer.begin() + readOffset);
    }
    return packets;
}

void TcpSession::QueueSend(const char* data, size_t size)
{
    if (m_shouldClose) return;

    if (m_sendBuffer.size() + size > MAX_SEND_BUFFER_SIZE)
    {
        MarkForClose();
        return;
    }

    m_sendBuffer.insert(m_sendBuffer.end(), data, data + size);
    FlushSend();
}

void TcpSession::FlushSend()
{
    size_t sentTotal = 0;

    while (sentTotal < m_sendBuffer.size())
    {
        const int remaining = static_cast<int>(m_sendBuffer.size() - sentTotal);
        const int sent = static_cast<int>(send(m_socket, m_sendBuffer.data() + sentTotal, remaining, 0));

        if (sent == SOCKET_ERROR)
        {
            // OSの送信バッファが一杯なだけ。続きは書き込み可能になってから送る
            if (SocketPlatform::IsWouldBlock(SocketPlatform::LastError())) break;

            MarkForClose();
            m_sendBuffer.clear();
            return;
        }
        sentTotal += static_cast<size_t>(sent);
    }

    if (sentTotal > 0)
    {
        m_sendBuffer.erase(m_sendBuffer.begin(), m_sendBuffer.begin() + sentTotal);
    }
}