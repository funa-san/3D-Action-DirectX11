#include "GameServer.h"

#include <cstdio>
#include <iostream>
#include <string>
#include <vector>

namespace
{
    /// @brief 起動時に出す「車の性能の基準がどう決まるか」
    std::string DescribeCarSettings(const std::optional<uint32_t>& officialHash)
    {
        if (!officialHash) return "not fixed (set by the first player)";

        char text[32];
        std::snprintf(text, sizeof(text), "%08X (official)", *officialHash);
        return text;
    }
}

bool GameServer::Init(uint16_t port, std::optional<uint32_t> officialCarParamsHash)
{
    m_port = port;
    if (officialCarParamsHash) m_room.SetOfficialCarParamsHash(*officialCarParamsHash);

    return m_sockets.Open(port);
}

void GameServer::Run()
{
    PrintStartupInfo();

    while (true)
    {
        fd_set readfds;
        fd_set writefds;
        if (!WaitForEvents(readfds, writefds)) break;

        const uint64_t nowMs = GameStateValidator::NowMs();

        // 1. 届いたものを読む
        if (FD_ISSET(m_sockets.GetListenSocket(), &readfds)) AcceptNewClient(nowMs);
        if (FD_ISSET(m_sockets.GetUdpSocket(), &readfds))    m_udp.ReceiveAll(nowMs);

        m_sessions.ReceiveAndFlush(readfds, writefds, nowMs,
            [this, nowMs](TcpSession& session, const std::vector<char>& packet)
            {
                m_match.HandlePacket(session, packet, nowMs);
            });

        // 2. 時間で進む処理（生存確認 → 切断した人の片付け → 試合の進行）
        m_sessions.UpdateTimeouts(nowMs);
        m_udp.LogClockRates(nowMs);
        m_sessions.RemoveClosed([this](const TcpSession& session) { OnSessionClosed(session); });
        m_match.Update(nowMs);
    }
}

void GameServer::PrintStartupInfo() const
{
    const std::optional<uint32_t> officialHash = m_room.GetOfficialCarParamsHash();

    std::cout << "=======================================\n";
    std::cout << " Dedicated Server Started! (Port:" << m_port << ")\n";
    std::cout << " Protocol Version: " << static_cast<int>(PROTOCOL_VERSION) << "\n";
    std::cout << " Car Settings: " << DescribeCarSettings(officialHash) << "\n";
    std::cout << "=======================================\n\n";

    // 公式の値が無いと、車の性能を書き換えた人が最初に入れば、その値が部屋の基準になってしまう
    if (!officialHash)
    {
        std::cout << "[Warning] No official car settings hash was given. The first player's settings become the room's.\n"
            "          Start with: DriftGameServer.exe <port> <hash> (the client prints it as \"Car settings hash\").\n\n";
    }
}

bool GameServer::WaitForEvents(fd_set& readfds, fd_set& writefds) const
{
    FD_ZERO(&readfds);
    FD_ZERO(&writefds);
    FD_SET(m_sockets.GetListenSocket(), &readfds);
    FD_SET(m_sockets.GetUdpSocket(), &readfds);
    m_sessions.AddToFdSets(readfds, writefds);

    // 定期処理のため、何も届かなくても一定時間で戻る
    timeval timeout = { 0, TICK_INTERVAL_MS * 1000 };
    if (select(0, &readfds, &writefds, nullptr, &timeout) == SOCKET_ERROR)
    {
        std::cout << "[Fatal Error] select failed. Error: " << WSAGetLastError() << "\n";
        return false;
    }
    return true;
}

void GameServer::AcceptNewClient(uint64_t nowMs)
{
    uint32_t peerIpV4 = 0;
    const SOCKET clientSocket = m_sockets.Accept(peerIpV4);
    if (clientSocket == INVALID_SOCKET) return;

    m_sessions.Add(clientSocket, peerIpV4, nowMs);
}

void GameServer::OnSessionClosed(const TcpSession& session)
{
    // 入室前に切れた人は、部屋にも UDP にも何も残っていない
    if (!session.IsJoined()) return;

    const uint8_t id = session.GetId();
    m_match.OnClientLeft(id);
    m_udp.ForgetClient(id);
}