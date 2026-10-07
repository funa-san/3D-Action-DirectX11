#include "ServerConnection.h"
#include "NetworkClock.h"

#include <cstdio>
#include <iostream>
#include <random>
#include <ctime>
#include <Windows.h>

ServerConnection::~ServerConnection()
{
    CloseSockets();
}

void ServerConnection::GenerateClientId()
{
    std::random_device rd;
    const unsigned int seed = rd() ^ static_cast<unsigned int>(std::time(nullptr))
        ^ static_cast<unsigned int>(GetCurrentProcessId());
    std::mt19937 engine(seed);
    std::uniform_int_distribution<int> dist(1, 250);
    m_myClientId = static_cast<uint8_t>(dist(engine));

    std::cout << "[Network] My Generated Client ID: " << static_cast<int>(m_myClientId) << std::endl;
}

bool ServerConnection::Connect(const NetworkConfig& config, uint32_t carParamsHash)
{
    if (!m_udp.Init(config.serverIp, config.serverPort))
    {
        std::cout << "[Network Error] Failed to init UDP." << std::endl;
        return false;
    }

    if (!m_tcp.Connect(config.serverIp, config.serverPort))
    {
        m_udp.Release();
        return false;
    }

    m_state = ConnectionState::Online;
    m_isJoined = false;

    // 接続し直したら時計合わせもやり直す
    m_clockSync.Reset();

    const uint32_t now = NetworkClock::NowMs();
    m_lastServerResponseMs = now;
    m_lastHeartbeatSentMs = now;
    m_lastPingSentMs = 0;

    // 車の性能のハッシュも一緒に送る（部屋の人と違えば、サーバーが入室を断る）
    char hashText[16];
    std::snprintf(hashText, sizeof(hashText), "%08X", carParamsHash);
    std::cout << "[Network] Car settings hash: " << hashText << std::endl;
    m_tcp.SendPacket(PacketJoin{ MakeHeader<PacketJoin>(PacketType::Join, m_myClientId), PROTOCOL_VERSION, carParamsHash });
    return true;
}

void ServerConnection::Disconnect()
{
    CloseSockets();
    m_state = ConnectionState::Offline;
    m_isJoined = false;
}

std::vector<std::vector<char>> ServerConnection::ReceiveTcp()
{
    std::vector<std::vector<char>> packets = m_tcp.ReceivePackets();

    // 何か届いた＝サーバーは生きている
    if (!packets.empty()) m_lastServerResponseMs = NetworkClock::NowMs();

    return packets;
}

bool ServerConnection::CheckAlive()
{
    if (m_state == ConnectionState::Rejected)
    {
        CloseSockets();
        return false;
    }

    const uint32_t now = NetworkClock::NowMs();

    // TCPが切れた、またはサーバーから長時間なにも届かない
    if (!m_tcp.IsConnected() || now - m_lastServerResponseMs > CONNECTION_TIMEOUT_MS)
    {
        std::cout << "[Network] Connection to server lost." << std::endl;
        CloseSockets();
        m_state = ConnectionState::Lost;
        return false;
    }

    if (now - m_lastHeartbeatSentMs >= HEARTBEAT_INTERVAL_MS)
    {
        m_lastHeartbeatSentMs = now;
        m_tcp.SendPacket(MakeHeader<PacketHeader>(PacketType::Heartbeat, m_myClientId));
    }
    return true;
}

void ServerConnection::OnJoinAccepted(uint8_t assignedId, uint32_t sessionToken)
{
    if (m_myClientId != assignedId)
    {
        std::cout << "[Network] Client ID was reassigned by server: "
            << static_cast<int>(m_myClientId) << " -> " << static_cast<int>(assignedId) << std::endl;
        m_myClientId = assignedId;
    }

    // 以後のUDPはすべてこのトークンを載せて送る（UDPの送信元は偽れるため、IPだけでは本人と言えない）
    m_udp.SetSessionToken(sessionToken);
    m_isJoined = true;
}

void ServerConnection::OnJoinRejected(JoinRejectReason reason)
{
    std::cout << "[Network] Join rejected. Reason: " << static_cast<int>(reason) << std::endl;

    m_rejectReason = reason;
    m_state = ConnectionState::Rejected;
}

void ServerConnection::ReceiveUdp(ReceivedPackets& out)
{
    m_udp.ReceivePackets(out);

    const uint32_t now = NetworkClock::NowMs();
    if (out.datagramCount > 0)
    {
        // UDPが届いていればサーバーは生きている
        m_lastServerResponseMs = now;

        // 往復したPingから、サーバーとの時差を求める
        for (const PacketPing& ping : out.pings)
        {
            m_clockSync.AddSample(ping, now);
        }
    }

    // 使う時差を、求めた時差へ少しずつ寄せる（何も届かなかったフレームも進める）
    m_clockSync.Update(now);
}

bool ServerConnection::SendPingIfDue()
{
    // 入室が許可されるまではサーバーに認証されていないので送らない
    if (!m_isJoined) return false;

    const uint32_t now = NetworkClock::NowMs();
    if (now - m_lastPingSentMs < m_clockSync.GetPingIntervalMs()) return false;
    m_lastPingSentMs = now;

    // 送信時刻をパケットに入れて往復させる（トークンは送信時に自動で入る）
    m_udp.SendPacket(PacketPing{ MakeHeader<PacketPing>(PacketType::Ping, m_myClientId), NO_SESSION_TOKEN, now, 0 });
    return true;
}

void ServerConnection::CloseSockets()
{
    m_udp.Release();
    m_tcp.Disconnect();
}