#include "GameServer.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iostream>
#include <string>
#include <random>

#pragma comment(lib, "ws2_32.lib")

// Windows 固有の UDP エラー(WSAECONNRESET)を無効化するための制御コード
#ifndef SIO_UDP_CONNRESET
#define SIO_UDP_CONNRESET _WSAIOW(IOC_VENDOR, 12)
#endif

namespace
{
    // 同じ警告でログが溢れないよう、1秒に1回だけ出力を許可する
    bool ShouldLog(uint64_t& lastLogMs, uint64_t nowMs)
    {
        if (nowMs - lastLogMs < 1000) return false;
        lastLogMs = nowMs;
        return true;
    }

    // UDPで受け付ける種類と、その正しいサイズ（0 は受け付けない）
    size_t GetExpectedUdpSize(PacketType type)
    {
        switch (type)
        {
        case PacketType::CarUpdate: return sizeof(PacketCarUpdate);
        case PacketType::Ping:      return sizeof(PacketPing);
        default:                    return 0;
        }
    }

    /**
     * @brief 入室ごとのトークンを作る（0 は「まだ無い」の意味なので使わない）
     * @details std::random_device は Windows では OS の暗号用の乱数を使うので、前の値から次を推測されにくい
     * @return 0 以外の乱数
     */
    uint32_t GenerateSessionToken()
    {
        std::random_device device;
        uint32_t token = NO_SESSION_TOKEN;
        while (token == NO_SESSION_TOKEN)
        {
            token = static_cast<uint32_t>(device());
        }
        return token;
    }

    const char* ToString(JoinRejectReason reason)
    {
        switch (reason)
        {
        case JoinRejectReason::RoomFull:            return "room is full";
        case JoinRejectReason::RaceInProgress:      return "race in progress";
        case JoinRejectReason::VersionMismatch:     return "protocol version mismatch";
        case JoinRejectReason::CarSettingsMismatch: return "car settings mismatch";
        }
        return "unknown";
    }
}

bool GameServer::Init(uint16_t port)
{
    WSADATA wsaData;
    if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0) return false;
    m_isWinsockStarted = true;

    m_port = port;
    return SetupSockets(port);
}

bool GameServer::SetupSockets(uint16_t port)
{
    m_udpSocket = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (m_udpSocket == INVALID_SOCKET)
    {
        std::cout << "[Fatal Error] Failed to create UDP socket. Error: " << WSAGetLastError() << "\n";
        return false;
    }

    u_long nonBlockingMode = 1;
    if (ioctlsocket(m_udpSocket, FIONBIO, &nonBlockingMode) != 0)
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

    sockaddr_in udpAddr = {};
    udpAddr.sin_family = AF_INET;
    udpAddr.sin_port = htons(port);
    udpAddr.sin_addr.s_addr = htonl(INADDR_ANY);
    if (bind(m_udpSocket, reinterpret_cast<sockaddr*>(&udpAddr), sizeof(udpAddr)) == SOCKET_ERROR)
    {
        std::cout << "[Fatal Error] Failed to bind UDP port " << port << ". Error: " << WSAGetLastError() << "\n";
        return false;
    }

    m_tcpListenSocket = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (m_tcpListenSocket == INVALID_SOCKET)
    {
        std::cout << "[Fatal Error] Failed to create TCP socket. Error: " << WSAGetLastError() << "\n";
        return false;
    }

    sockaddr_in tcpAddr = {};
    tcpAddr.sin_family = AF_INET;
    tcpAddr.sin_port = htons(port);
    tcpAddr.sin_addr.s_addr = htonl(INADDR_ANY);
    if (bind(m_tcpListenSocket, reinterpret_cast<sockaddr*>(&tcpAddr), sizeof(tcpAddr)) == SOCKET_ERROR)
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

void GameServer::Cleanup()
{
    // セッションの破棄でソケットも閉じられる
    m_tcpClients.clear();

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

void GameServer::Run()
{
    std::cout << "=======================================\n";
    std::cout << " Dedicated Server Started! (Port:" << m_port << ")\n";
    std::cout << " Protocol Version: " << static_cast<int>(PROTOCOL_VERSION) << "\n";
    std::cout << "=======================================\n\n";

    while (true)
    {
        fd_set readfds;
        fd_set writefds;
        FD_ZERO(&readfds);
        FD_ZERO(&writefds);
        FD_SET(m_tcpListenSocket, &readfds);
        FD_SET(m_udpSocket, &readfds);

        for (const auto& session : m_tcpClients)
        {
            FD_SET(session->GetSocket(), &readfds);

            // 送り残しがある相手だけ、書き込み可能になったかを監視する
            if (session->HasPendingSend()) FD_SET(session->GetSocket(), &writefds);
        }

        // 定期処理のため、何も届かなくても一定時間で戻る
        timeval timeout = { 0, TICK_INTERVAL_MS * 1000 };
        if (select(0, &readfds, &writefds, nullptr, &timeout) == SOCKET_ERROR)
        {
            std::cout << "[Fatal Error] select failed. Error: " << WSAGetLastError() << "\n";
            break;
        }

        const uint64_t nowMs = GameStateValidator::NowMs();

        if (FD_ISSET(m_tcpListenSocket, &readfds)) HandleNewConnection(nowMs);
        if (FD_ISSET(m_udpSocket, &readfds))       HandleUdpData(nowMs);

        for (auto& session : m_tcpClients)
        {
            const SOCKET sock = session->GetSocket();
            try
            {
                if (FD_ISSET(sock, &readfds))  HandleTcpData(*session, nowMs);
                if (FD_ISSET(sock, &writefds)) session->FlushSend();
            }
            catch (const std::exception& e)
            {
                // 1クライアントの異常でサーバー全体を止めない
                std::cout << "[TCP] " << e.what() << " Disconnecting.\n";
                session->MarkForClose();
            }
        }

        UpdateConnections(nowMs);
        LogClockRates(nowMs);
        RemoveClosedSessions();
        UpdateRaceStart(nowMs);
        UpdateRaceResult(nowMs);
    }
}

void GameServer::HandleNewConnection(uint64_t nowMs)
{
    sockaddr_in peerAddr = {};
    int peerLen = sizeof(peerAddr);

    SOCKET newSock = accept(m_tcpListenSocket, reinterpret_cast<sockaddr*>(&peerAddr), &peerLen);
    if (newSock == INVALID_SOCKET) return;

    // 監視できる数を超える接続は受け付けない
    if (m_tcpClients.size() >= MAX_CONNECTIONS)
    {
        std::cout << "[TCP] Too many connections. Refused.\n";
        closesocket(newSock);
        return;
    }

    // 1クライアントの遅延でサーバー全体が止まらないよう非ブロッキングにする
    u_long nonBlockingMode = 1;
    if (ioctlsocket(newSock, FIONBIO, &nonBlockingMode) != 0)
    {
        closesocket(newSock);
        return;
    }

    // 小さなパケットを溜めずにすぐ送る
    BOOL noDelay = TRUE;
    setsockopt(newSock, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char*>(&noDelay), sizeof(noDelay));

    m_tcpClients.push_back(std::make_unique<TcpSession>(newSock, peerAddr.sin_addr.S_un.S_addr, nowMs));
    std::cout << "[TCP] New connection accepted. Waiting for Join packet...\n";
}

void GameServer::HandleTcpData(TcpSession& session, uint64_t nowMs)
{
    char buffer[MAX_PACKET_SIZE];

    // 受信バッファが空になるまで読み切る
    while (true)
    {
        const int received = recv(session.GetSocket(), buffer, sizeof(buffer), 0);

        if (received > 0)
        {
            session.AppendData(buffer, received);
            session.Touch(nowMs);
            continue;
        }

        if (received == 0) throw std::runtime_error("Connection closed by peer.");

        const int error = WSAGetLastError();
        if (error == WSAEWOULDBLOCK) break;

        throw std::runtime_error("recv failed. Error: " + std::to_string(error));
    }

    for (const auto& packet : session.ExtractPackets())
    {
        // 入室拒否などで切断が決まったら、残りは処理しない
        if (session.ShouldClose()) break;
        ProcessTcpPacket(session, packet, nowMs);
    }
}

void GameServer::ProcessTcpPacket(TcpSession& session, const std::vector<char>& packet, uint64_t nowMs)
{
    PacketHeader header;
    if (!TryParsePacket(packet.data(), packet.size(), header)) return;

    if (header.type == PacketType::Join)
    {
        HandleJoinPacket(session, packet);
        return;
    }

    // 入室前の相手からは Join 以外を受け付けない
    if (!session.IsJoined()) return;

    switch (header.type)
    {
    case PacketType::Ready:
        HandleReadyPacket(session, packet, nowMs);
        break;

    case PacketType::LoadComplete:
        m_room.MarkLoaded(session.GetId());
        break;

    case PacketType::FinishReport:
        HandleFinishReport(session, packet, nowMs);
        break;

    case PacketType::LobbyReturn:
    {
        const MatchPhase before = m_room.GetPhase();
        m_room.ReturnToLobby(session.GetId());
        LogIfReturnedToLobby(before);
        break;
    }

    case PacketType::Heartbeat:
        // 受信時刻の更新は HandleTcpData で済んでいる
        break;

    default:
        std::cout << "[Security] Client " << static_cast<int>(session.GetId())
            << " sent an unexpected packet type (" << static_cast<int>(header.type) << "). Dropped.\n";
        break;
    }
}

void GameServer::HandleJoinPacket(TcpSession& session, const std::vector<char>& packet)
{
    if (session.IsJoined())
    {
        std::cout << "[Security] Duplicate Join from client " << static_cast<int>(session.GetId()) << ". Ignored.\n";
        return;
    }

    // ビルドの食い違いは原因の分かりにくい不具合になるので、入口で弾く
    PacketJoin join;
    if (!TryParsePacket(packet.data(), packet.size(), join) || join.protocolVersion != PROTOCOL_VERSION)
    {
        RejectJoin(session, JoinRejectReason::VersionMismatch);
        return;
    }

    JoinRejectReason reason;
    if (!m_room.CanJoin(join.carParamsHash, reason))
    {
        // 車の設定の食い違いは、どの値どうしが違ったかを残す（直す時に、どちらの PC のファイルかが分かる）
        if (reason == JoinRejectReason::CarSettingsMismatch)
        {
            char text[96];
            std::snprintf(text, sizeof(text), "[Match] Car settings differ (room: %08X, client: %08X).\n",
                m_room.GetCarParamsHash(), join.carParamsHash);
            std::cout << text;
        }
        RejectJoin(session, reason);
        return;
    }

    uint8_t finalId = 0;
    if (!m_idAllocator.Allocate(join.header.clientId, m_tcpClients, finalId))
    {
        RejectJoin(session, JoinRejectReason::RoomFull);
        return;
    }

    if (finalId != join.header.clientId)
    {
        std::cout << "[TCP] Client ID " << static_cast<int>(join.header.clientId)
            << " was already in use. Reassigned to " << static_cast<int>(finalId) << ".\n";
    }

    // UDPで本人だと確かめるためのトークンを決める（値そのものはログに出さない）
    const uint32_t sessionToken = GenerateSessionToken();
    session.Join(finalId, sessionToken);
    std::cout << "[TCP] Client ID " << static_cast<int>(finalId) << " joined.\n";

    // 既存プレイヤーを入室順に、準備状態と一緒に教える
    // クライアントは届いた順に並べるので、この順序がそのままスタートグリッドになる
    for (const MatchRoom::Member& member : m_room.GetMembers())
    {
        session.Send(MakeHeader<PacketHeader>(PacketType::Join, member.id));
        session.Send(PacketReady{
            MakeHeader<PacketReady>(PacketType::Ready, member.id),
            member.isReady ? ReadyState::Ready : ReadyState::NotReady });
    }

    m_room.AddMember(finalId, join.carParamsHash);

    // 最初の1人の車の性能が、この部屋の基準になる
    if (m_room.GetMembers().size() == 1)
    {
        char text[80];
        std::snprintf(text, sizeof(text), "[Match] Car settings of this room: %08X.\n", m_room.GetCarParamsHash());
        std::cout << text;
    }

    // 既存プレイヤーの「後」に送ることで、本人のリストが「既存…→自分」の順になる
    // トークンはTCPで本人にだけ渡す（他の人には教えない）
    session.Send(PacketJoinAccepted{
        MakeHeader<PacketJoinAccepted>(PacketType::JoinAccepted, finalId), sessionToken });

    // 既存プレイヤーへ新規参加を通知する
    BroadcastTcp(MakeHeader<PacketHeader>(PacketType::Join, finalId), &session);
}

void GameServer::HandleReadyPacket(TcpSession& session, const std::vector<char>& packet, uint64_t nowMs)
{
    PacketReady ready;
    if (!TryParsePacket(packet.data(), packet.size(), ready)) return;

    const uint8_t id = session.GetId();

    if (ready.state == ReadyState::StartGame)
    {
        // ホストか・全員準備完了かはサーバーだけが判定する
        if (!m_room.TryStartRace(id, nowMs))
        {
            std::cout << "[Match] Start request from client " << static_cast<int>(id) << " was rejected.\n";
            return;
        }

        std::cout << "[Match] Race started. Waiting for everyone to load...\n";

        // ホスト自身にも送り、全員が同じ合図で読み込みを始める
        BroadcastTcp(PacketReady{ MakeHeader<PacketReady>(PacketType::Ready, id), ReadyState::StartGame });
        return;
    }

    const bool isReady = (ready.state == ReadyState::Ready);
    if (!m_room.SetReady(id, isReady)) return;

    // IDはサーバーが確定させた値に差し替え、状態も正規化してから中継する
    BroadcastTcp(PacketReady{
        MakeHeader<PacketReady>(PacketType::Ready, id),
        isReady ? ReadyState::Ready : ReadyState::NotReady }, &session);
}

void GameServer::HandleFinishReport(TcpSession& session, const std::vector<char>& packet, uint64_t nowMs)
{
    PacketFinishReport report;
    if (!TryParsePacket(packet.data(), packet.size(), report)) return;

    const uint8_t id = session.GetId();
    if (!m_room.ReportFinish(id, report.raceTimeMs, nowMs))
    {
        std::cout << "[Match] Finish report from client " << static_cast<int>(id) << " was ignored.\n";
        return;
    }

    // 完走の確定は、進行度がゴールに届いたのを確かめてから MatchRoom が行う
    std::cout << "[Match] Finish report from client " << static_cast<int>(id)
        << " received: " << report.raceTimeMs << " ms\n";
}

void GameServer::RejectJoin(TcpSession& session, JoinRejectReason reason)
{
    std::cout << "[TCP] Join rejected: " << ToString(reason) << "\n";

    // 理由を送ってから切断する（送り残しはセッション破棄時に送る）
    session.Send(PacketJoinRejected{ MakeHeader<PacketJoinRejected>(PacketType::JoinRejected, 0), reason });
    session.MarkForClose();
}

void GameServer::HandleUdpData(uint64_t nowMs)
{
    char buffer[MAX_PACKET_SIZE];

    for (int i = 0; i < MAX_DATAGRAMS_PER_TICK; ++i)
    {
        // recvfrom が書き換えるため毎回セットし直す
        sockaddr_in from = {};
        int fromLen = sizeof(from);

        const int received = recvfrom(m_udpSocket, buffer, sizeof(buffer), 0,
            reinterpret_cast<sockaddr*>(&from), &fromLen);

        if (received == SOCKET_ERROR)
        {
            const int error = WSAGetLastError();
            if (error == WSAEWOULDBLOCK) break;

            // 1件分のエラーなので、後続は読み続ける
            if (error == WSAECONNRESET || error == WSAEMSGSIZE) continue;

            std::cout << "[UDP] recvfrom failed. Error: " << error << "\n";
            break;
        }

        HandleDatagram(buffer, received, from, nowMs);
    }
}

void GameServer::HandleDatagram(const char* data, int size, const sockaddr_in& from, uint64_t nowMs)
{
    PacketHeader header;
    if (!TryParsePacket(data, static_cast<size_t>(size), header)) return;

    // 宣言サイズ・実サイズ・種類ごとの正しいサイズがすべて一致するものだけ扱う
    const size_t expectedSize = GetExpectedUdpSize(header.type);
    if (expectedSize == 0 || header.packetSize != expectedSize || static_cast<size_t>(size) != expectedSize) return;

    // UDPのパケットはすべて、ヘッダーの直後にトークンがある（NetworkPacket.h で位置を固定している）
    uint32_t sessionToken = NO_SESSION_TOKEN;
    std::memcpy(&sessionToken, data + UDP_SESSION_TOKEN_OFFSET, sizeof(sessionToken));

    // UDPは送信元を偽れるので、入室時にTCPで本人にだけ渡したトークンと、TCPと同じIPの両方を確かめる
    // （IPだけだと、同じ家や学校の回線にいる他人がこのIDを名乗れてしまう）
    TcpSession* owner = FindSessionById(header.clientId);
    const char* rejectReason = nullptr;
    if (owner == nullptr)                                       rejectReason = "not joined";
    else if (sessionToken != owner->GetSessionToken())          rejectReason = "wrong session token";
    else if (owner->GetPeerIpV4() != from.sin_addr.S_un.S_addr) rejectReason = "IP address mismatch";

    if (rejectReason != nullptr)
    {
        if (ShouldLog(m_lastSpoofLogMs, nowMs))
        {
            std::cout << "[Security] Rejected UDP packet claiming client "
                << static_cast<int>(header.clientId) << " (" << rejectReason << ").\n";
        }
        return;
    }

    // UDPが届いていれば生きている（TCPの再送待ちで誤って切断しないため）
    owner->Touch(nowMs);

    // ポートはNATで変わりうるので、毎回最新の送信元を控える
    m_udpClients[header.clientId] = from;
    m_udpClientActive[header.clientId] = true;

    // ここから先はサイズ検証済みなので、読み取りは必ず成功する
    switch (header.type)
    {
    case PacketType::Ping:
    {
        PacketPing ping;
        TryParsePacket(data, static_cast<size_t>(size), ping);

        // クライアントが送った時刻と受け取った時刻を並べ、その PC の時計の進む速さを測る
        m_clockMonitor.OnPing(header.clientId, ping.clientTimeMs, nowMs);

        ping.serverTimeMs = static_cast<uint32_t>(nowMs);

        // サーバーから出すパケットにはトークンを載せない
        ping.sessionToken = NO_SESSION_TOKEN;

        sendto(m_udpSocket, reinterpret_cast<const char*>(&ping), sizeof(ping), 0,
            reinterpret_cast<const sockaddr*>(&from), sizeof(from));
        break;
    }

    case PacketType::CarUpdate:
    {
        PacketCarUpdate update;
        TryParsePacket(data, static_cast<size_t>(size), update);

        if (!m_stateValidator.ValidateCarUpdate(update, nowMs))
        {
            if (ShouldLog(m_lastCheatLogMs, nowMs))
            {
                std::cout << "[Anti-Cheat] Rejected suspicious CarUpdate from client "
                    << static_cast<int>(header.clientId) << ".\n";
            }
            return;
        }

        // 進行度は未完走の順位付けと、ゴール報告の確認に使う（受信時刻も一緒に渡す）
        m_room.UpdateProgress(header.clientId, update.raceProgress, nowMs);

        // トークンは本人とサーバーだけの秘密なので、消してから他の人へ中継する
        // （届いたバイト列をそのまま中継すると、他の人にトークンを配ってしまう）
        update.sessionToken = NO_SESSION_TOKEN;
        BroadcastUdp(reinterpret_cast<const char*>(&update), static_cast<int>(sizeof(update)), header.clientId);
        break;
    }

    default:
        break;
    }
}

void GameServer::UpdateConnections(uint64_t nowMs)
{
    const bool shouldSendHeartbeat = (nowMs - m_lastHeartbeatMs >= HEARTBEAT_INTERVAL_MS);
    if (shouldSendHeartbeat) m_lastHeartbeatMs = nowMs;

    for (auto& session : m_tcpClients)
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

void GameServer::UpdateRaceStart(uint64_t nowMs)
{
    const bool isEveryoneLoaded = m_room.IsEveryoneLoaded();
    if (!m_room.TryBeginCountdown(nowMs)) return;

    std::cout << (isEveryoneLoaded
        ? "[Match] Everyone loaded. Countdown started.\n"
        : "[Match] Load timed out. Countdown started without waiting.\n");

    // 残り時間ではなく「GOのサーバー時刻」を送る（届くまでの遅延に関係なく、全員が同じ瞬間にGO）
    BroadcastTcp(PacketCountdown{
        MakeHeader<PacketCountdown>(PacketType::Countdown, 0),
        static_cast<uint32_t>(nowMs),
        static_cast<uint32_t>(m_room.GetGoTimeMs()) });
}

void GameServer::UpdateRaceResult(uint64_t nowMs)
{
    PacketRaceResult result = {};
    if (!m_room.TryBuildResult(nowMs, result)) return;

    result.header = MakeHeader<PacketRaceResult>(PacketType::RaceResult, 0);

    // 報告されたタイムと確定したタイムを並べて出す（進行度で補正したかがログで分かる）
    std::cout << "[Match] Race result:\n";
    for (int i = 0; i < result.entryCount; ++i)
    {
        const RaceResultEntry entry = result.entries[i];
        std::cout << "  " << (i + 1) << ". client " << static_cast<int>(entry.clientId);

        const MatchRoom::Member* member = nullptr;
        for (const MatchRoom::Member& m : m_room.GetMembers())
        {
            if (m.id == entry.clientId)
            {
                member = &m;
                break;
            }
        }

        if (entry.finishTimeMs == DNF_TIME_MS)
        {
            std::cout << "  DNF";
            if (member != nullptr && member->hasReported)
            {
                std::cout << " (report " << member->reportedTimeMs << " ms was not confirmed by progress)";
            }
        }
        else
        {
            const uint32_t finishTimeMs = entry.finishTimeMs;
            std::cout << "  " << finishTimeMs << " ms";
            if (member != nullptr && member->reportedTimeMs != finishTimeMs)
            {
                std::cout << " (reported " << member->reportedTimeMs << " ms, corrected by progress)";
            }
        }
        std::cout << "\n";
    }

    // 全員に同じ結果を配る（端末ごとに順位が食い違わない）
    BroadcastTcp(result);
}

void GameServer::RemoveClosedSessions()
{
    // Leave の送信失敗で別の相手の切断が決まることもあるため、無くなるまで繰り返す
    while (true)
    {
        auto it = std::find_if(m_tcpClients.begin(), m_tcpClients.end(),
            [](const std::unique_ptr<TcpSession>& s) { return s->ShouldClose(); });
        if (it == m_tcpClients.end()) break;

        // 先に一覧から外してから通知する（本人へ Leave を送らないため）
        std::unique_ptr<TcpSession> closed = std::move(*it);
        m_tcpClients.erase(it);
        OnSessionClosed(*closed);
    } // closed の破棄でソケットが閉じられる
}

void GameServer::OnSessionClosed(const TcpSession& session)
{
    if (!session.IsJoined()) return;

    const uint8_t id = session.GetId();
    std::cout << "[TCP] Client ID " << static_cast<int>(id) << " left.\n";

    const MatchPhase before = m_room.GetPhase();
    m_room.RemoveMember(id);
    LogIfReturnedToLobby(before);

    m_udpClientActive[id] = false;
    m_stateValidator.ResetClient(id);
    m_clockMonitor.ResetClient(id);

    // 残った全員に通知し、その人の車や参加枠を片付けさせる
    BroadcastTcp(MakeHeader<PacketHeader>(PacketType::Leave, id));
}

void GameServer::LogIfReturnedToLobby(MatchPhase before) const
{
    if (before == MatchPhase::InRace && m_room.GetPhase() == MatchPhase::Lobby)
    {
        std::cout << "[Match] Everyone is back in the lobby. Accepting new players.\n";
    }
}

void GameServer::LogClockRates(uint64_t nowMs)
{
    if (nowMs - m_lastClockLogMs < CLOCK_LOG_INTERVAL_MS) return;
    m_lastClockLogMs = nowMs;

    for (const auto& session : m_tcpClients)
    {
        if (!session->IsJoined() || session->ShouldClose()) continue;

        // 測り始めて間もない人は、まだ出さない（遅れの揺れで値がぶれるため）
        const std::optional<double> rateError = m_clockMonitor.GetRateError(session->GetId());
        if (!rateError) continue;

        // std::cout の書式（fixed など）は後のログにも残るので、文字列にしてから出す
        char text[128];
        if (std::abs(*rateError) > ClockRateMonitor::SUSPICIOUS_RATE)
        {
            std::snprintf(text, sizeof(text), "[Anti-Cheat] Client ID %d: clock runs %+.2f%%. Possible speed hack.",
                static_cast<int>(session->GetId()), *rateError * 100.0);
        }
        else
        {
            std::snprintf(text, sizeof(text), "[Clock] Client ID %d: clock rate %+.0f ppm.",
                static_cast<int>(session->GetId()), *rateError * 1000000.0);
        }
        std::cout << text << "\n";
    }
}

TcpSession* GameServer::FindSessionById(uint8_t id)
{
    for (auto& session : m_tcpClients)
    {
        if (session->IsJoined() && session->GetId() == id) return session.get();
    }
    return nullptr;
}

void GameServer::BroadcastUdp(const char* data, int size, uint8_t excludeId)
{
    for (int i = 0; i < MAX_PLAYERS; ++i)
    {
        if (m_udpClientActive[i] && i != excludeId)
        {
            sendto(m_udpSocket, data, size, 0, reinterpret_cast<const sockaddr*>(&m_udpClients[i]), sizeof(sockaddr_in));
        }
    }
}