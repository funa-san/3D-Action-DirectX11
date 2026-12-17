#include "GameServer.h"

#include <algorithm>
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

bool GameServer::Init(uint16_t port, std::optional<uint32_t> officialCarParamsHash, ItemTransport itemTransport, bool checksCourse)
{
    // 起動時のログからクライアントにも送れるよう、何かを出す前に std::cout を横取りする
    m_logTap.Install();

    m_port = port;
    m_checksCourse = checksCourse;
    m_reliable.SetItemTransport(itemTransport);
    if (checksCourse) m_rooms.EnableCourseCheck();
    if (officialCarParamsHash) m_rooms.SetOfficialCarParamsHash(*officialCarParamsHash);

    return m_sockets.Open(port);
}

void GameServer::Run()
{
    PrintStartupInfo();

    while (Tick())
    {
    }
}

bool GameServer::Tick(long waitMs)
{
    fd_set readfds;
    fd_set writefds;
    if (!WaitForEvents(readfds, writefds, waitMs)) return false;

    const uint64_t nowMs = GameStateValidator::NowMs();

    // 届いたものを読む
    if (FD_ISSET(m_sockets.GetListenSocket(), &readfds)) AcceptNewClient(nowMs);
    if (FD_ISSET(m_sockets.GetUdpSocket(), &readfds))    m_udp.ReceiveAll(nowMs);

    m_sessions.ReceiveAndFlush(readfds, writefds, nowMs,
        [this, nowMs](TcpSession& session, const std::vector<char>& packet)
        {
            m_rooms.HandlePacket(session, packet, nowMs);
        });

    // 時間で進む処理（生存確認 → 切断した人の片付け → 試合の進行）
    m_sessions.UpdateTimeouts(nowMs);
    m_udp.LogClockRates(nowMs);
    m_sessions.RemoveClosed([this](const TcpSession& session) { OnSessionClosed(session); });
    m_rooms.Update(nowMs);

    // RUDP：このティックで預けた知らせ・送り直す時になった知らせ・まだ返していない確認を送る
    m_udp.FlushReliable(nowMs);

    // このティックで出したログを、入室している人のゲーム画面にも送る
    ForwardServerLog();
    return true;
}

void GameServer::ForwardServerLog()
{
    // 先に、それまでの行を受け取り済みの人へ新しい行を配る
    const std::vector<std::string> newLines = m_logTap.TakeNewLines();
    for (const std::string& line : newLines)
    {
        const std::vector<char> packet = BuildServerLogPacket(line);
        for (const auto& session : m_sessions.GetAll())
        {
            if (!session->IsJoined() || session->ShouldClose() || !session->HasReceivedLogHistory()) continue;
            session->SendBytes(packet);
        }
    }

    // 入室したばかりの人には、最近の行をまとめて送る（今配った新しい行も、この中に入っている）
    for (const auto& session : m_sessions.GetAll())
    {
        if (!session->IsJoined() || session->ShouldClose() || session->HasReceivedLogHistory()) continue;

        for (const std::string& line : m_logTap.GetHistory())
        {
            session->SendBytes(BuildServerLogPacket(line));
        }
        session->MarkLogHistorySent();
    }
}

void GameServer::PrintStartupInfo() const
{
    const std::optional<uint32_t> officialHash = m_rooms.GetOfficialCarParamsHash();

    std::cout << "=======================================\n";
    std::cout << " Dedicated Server Started! (Port:" << m_port << ")\n";
    std::cout << " Protocol Version: " << static_cast<int>(PROTOCOL_VERSION) << "\n";
    std::cout << " Rooms: " << ROOM_COUNT << " (up to " << MatchRoom::MAX_MEMBERS << " players each)\n";
    std::cout << " Car Settings: " << DescribeCarSettings(officialHash) << "\n";
    std::cout << " Course Check: " << (m_checksCourse ? "on" : "off") << "\n";
    std::cout << " Item Messages: " << ((m_reliable.GetItemTransport() == ItemTransport::Tcp) ? "TCP (for comparison)" : "RUDP") << "\n";

    // 計算し直しに使う公式の性能（Shared/CarPhysicsCore.h）と同じハッシュの部屋だけ、車の動きを計算し直す
    const uint32_t resimHash = CarPhysicsCore::HashParams(OFFICIAL_CAR_PARAMS);
    char resimText[128];
    std::snprintf(resimText, sizeof(resimText), " Re-simulation: rooms with car settings %08X (stops relaying cars that keep differing)", resimHash);
    std::cout << resimText << "\n";
    std::cout << "=======================================\n\n";

    if (officialHash && *officialHash != resimHash)
    {
        std::cout << "[Warning] The official car settings hash differs from OFFICIAL_CAR_PARAMS in Shared/CarPhysicsCore.h.\n"
            "          Car motion will not be re-simulated. Update OFFICIAL_CAR_PARAMS to match car_physics.json.\n\n";
    }

    // 公式の値が無いと、車の性能を書き換えた人が最初に入れば、その値が部屋の基準になってしまう
    if (!officialHash)
    {
        std::cout << "[Warning] No official car settings hash was given. The first player's settings become the room's.\n"
            "          Start with: DriftGameServer.exe <port> <hash> (the client prints it as \"Car settings hash\").\n\n";
    }
}

bool GameServer::WaitForEvents(fd_set& readfds, fd_set& writefds, long waitMs) const
{
    FD_ZERO(&readfds);
    FD_ZERO(&writefds);
    FD_SET(m_sockets.GetListenSocket(), &readfds);
    FD_SET(m_sockets.GetUdpSocket(), &readfds);
    SOCKET maxSocket = (std::max)(m_sockets.GetListenSocket(), m_sockets.GetUdpSocket());
    m_sessions.AddToFdSets(readfds, writefds, maxSocket);

    // 定期処理のため、何も届かなくても一定時間で戻る
    timeval timeout = { waitMs / 1000, (waitMs % 1000) * 1000 };
    if (select(SocketPlatform::SelectCount(maxSocket), &readfds, &writefds, nullptr, &timeout) == SOCKET_ERROR)
    {
        // Linux では、Ctrl+C などのシグナルで待ちが途中で起こされることがある（EINTR）。エラーではないので次のティックへ
#ifndef _WIN32
        if (errno == EINTR)
        {
            FD_ZERO(&readfds);
            FD_ZERO(&writefds);
            return true;
        }
#endif
        std::cout << "[Fatal Error] select failed. Error: " << SocketPlatform::LastError() << "\n";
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

    m_rooms.OnClientLeft(session);
    m_udp.ForgetClient(session.GetId());
}