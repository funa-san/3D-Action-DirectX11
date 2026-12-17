#include "Connection/ClientSessions.h"

#include <algorithm>
#include <iostream>

void ClientSessions::Add(SOCKET clientSocket, uint32_t peerIpV4, uint64_t nowMs)
{
    // 先にセッションにしておけば、断る時もデストラクタがソケットを閉じてくれる
    auto session = std::make_unique<TcpSession>(clientSocket, peerIpV4, nowMs);

    // 監視できる数を超える接続は受け付けない
    if (m_sessions.size() >= MAX_CONNECTIONS)
    {
        std::cout << "[TCP] Too many connections. Refused.\n";
        return;
    }

    m_sessions.push_back(std::move(session));
    std::cout << "[TCP] New connection accepted. Waiting for Join packet...\n";
}

void ClientSessions::AddToFdSets(fd_set& readfds, fd_set& writefds, SOCKET& maxSocket) const
{
    for (const auto& session : m_sessions)
    {
        FD_SET(session->GetSocket(), &readfds);
        maxSocket = (std::max)(maxSocket, session->GetSocket());

        // 送り残しがある相手だけ、書き込み可能になったかを監視する
        if (session->HasPendingSend()) FD_SET(session->GetSocket(), &writefds);
    }
}

void ClientSessions::ReceiveAndFlush(const fd_set& readfds, const fd_set& writefds, uint64_t nowMs, const PacketHandler& onPacket)
{
    for (auto& session : m_sessions)
    {
        const SOCKET sessionSocket = session->GetSocket();
        try
        {
            if (FD_ISSET(sessionSocket, &readfds))
            {
                session->ReceiveAvailable(nowMs);

                for (const auto& packet : session->ExtractPackets())
                {
                    // 入室拒否などで切断が決まったら、残りは処理しない
                    if (session->ShouldClose()) break;
                    onPacket(*session, packet);
                }
            }

            if (FD_ISSET(sessionSocket, &writefds)) session->FlushSend();
        }
        catch (const std::exception& e)
        {
            // 1クライアントの異常でサーバー全体を止めない
            std::cout << "[TCP] " << e.what() << " Disconnecting.\n";
            session->MarkForClose();
        }
    }
}

void ClientSessions::UpdateTimeouts(uint64_t nowMs)
{
    const bool shouldSendHeartbeat = (nowMs - m_lastHeartbeatMs >= HEARTBEAT_INTERVAL_MS);
    if (shouldSendHeartbeat) m_lastHeartbeatMs = nowMs;

    for (auto& session : m_sessions)
    {
        if (session->ShouldClose()) continue;

        if (!session->IsJoined())
        {
            if (nowMs - session->GetConnectedMs() > JOIN_TIMEOUT_MS)
            {
                std::cout << "[TCP] Join timed out. Disconnecting.\n";
                session->MarkForClose();
            }
            continue;
        }

        // ケーブル抜けなど、切断の合図が届かない切れ方はここで検知する
        if (nowMs - session->GetLastRecvMs() > CONNECTION_TIMEOUT_MS)
        {
            std::cout << "[TCP] Client ID " << static_cast<int>(session->GetId()) << " timed out.\n";
            session->MarkForClose();
            continue;
        }

        if (shouldSendHeartbeat)
        {
            session->Send(MakeHeader<PacketHeader>(PacketType::Heartbeat, session->GetId()));
        }
    }
}

void ClientSessions::RemoveClosed(const ClosedHandler& onClosed)
{
    while (true)
    {
        auto it = std::find_if(m_sessions.begin(), m_sessions.end(),
            [](const std::unique_ptr<TcpSession>& session) { return session->ShouldClose(); });
        if (it == m_sessions.end()) break;

        // 先に一覧から外してから知らせる（本人へ Leave を送らないため）
        std::unique_ptr<TcpSession> closed = std::move(*it);
        m_sessions.erase(it);
        onClosed(*closed);
    } // closed の破棄でソケットが閉じられる
}

TcpSession* ClientSessions::FindJoined(uint8_t id)
{
    for (auto& session : m_sessions)
    {
        if (session->IsJoined() && session->GetId() == id) return session.get();
    }
    return nullptr;
}