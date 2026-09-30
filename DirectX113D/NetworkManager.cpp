#include "NetworkManager.h"
#include <iostream>

NetworkManager::NetworkManager() : m_socket(INVALID_SOCKET), m_isInitialized(false), m_outSequence(0)
{
    m_clientSequences.fill(0); // 固定長配列をゼロクリア
    m_hasSequence.fill(false);
}

NetworkManager::~NetworkManager()
{
    Release();
}

bool NetworkManager::Init(const std::string& serverIp, uint16_t serverPort)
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

void NetworkManager::Release()
{
    if (m_socket != INVALID_SOCKET)
    {
        closesocket(m_socket);
        m_socket = INVALID_SOCKET;
    }

    m_isInitialized = false;

    // ロビーへ入り直すたびにInit/Releaseされるため、
    // 前回セッションのシーケンス履歴を引きずらないようクリアする
    m_clientSequences.fill(0);
    m_hasSequence.fill(false);

    // 順序逆転の再現で預かっていたパケットも捨てる（次のセッションに古い座標が混ざらないように）
    m_hasHeldPkt = false;

    // トークンは入室ごとに変わるので、前回のものは捨てる
    m_sessionToken = NO_SESSION_TOKEN;
    m_corruptNextToken = false;

    // どの失敗経路を通っても、Startupした分だけ必ずCleanupされる
    m_winsock.Shutdown();
}

bool NetworkManager::ProcessReceivedPacket(const PacketCarUpdate& packet)
{
    const uint8_t id = packet.header.clientId;

    // クライアントID（0~255）をそのまま固定長配列(std::array)のインデックスとして使用することで、
    // メモリ確保ゼロ、かつ検索速度 O(1) でのシーケンスチェックを実現。
    if (!m_hasSequence[id])
    {
        m_clientSequences[id] = packet.sequence;
        m_hasSequence[id] = true;
        return true;
    }

    // シーケンス番号のオーバーフロー（一周回って0に戻る現象）を考慮し、符号付きで差分をとる
    const int32_t sequenceDifference = static_cast<int32_t>(packet.sequence - m_clientSequences[id]);

    // 差分が正（新しく発行されたパケット）の場合のみ受理する
    if (sequenceDifference > 0)
    {
        m_clientSequences[id] = packet.sequence;
        return true;
    }

    // 遅延による古いパケット、または重複パケットは破棄（過去に巻き戻るバグを防止）
    return false;
}

void NetworkManager::ResetClientSequence(uint8_t id)
{
    m_clientSequences[id] = 0;
    m_hasSequence[id] = false;
}

void NetworkManager::ReceivePackets(ReceivedPackets& out)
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

void NetworkManager::DispatchDatagram(const char* data, size_t size, ReceivedPackets& out)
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
        PacketCarUpdate packet;
        if (TryParsePacket(data, size, packet))
        {
            HandleCarUpdate(packet, out.carUpdates);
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

    default:
        // 未知の種別は無視する（新しいパケットが増えても古いクライアントが壊れないように）
        break;
    }
}

void NetworkManager::HandleCarUpdate(const PacketCarUpdate& packet, std::vector<PacketCarUpdate>& out)
{
    // 順序検証に合格したものだけを結果に積み、破棄したものはカウントする
    auto accept = [&](const PacketCarUpdate& pkt)
        {
            if (ProcessReceivedPacket(pkt)) out.push_back(pkt);
            else m_discardedOldPackets++;
        };

    // 通常時はそのまま処理する
    if (!m_simOutOfOrder)
    {
        accept(packet);
        return;
    }

    // 順序逆転シミュレーション：最初の1つは保留し、次が来るのを待つ
    if (!m_hasHeldPkt)
    {
        m_heldPkt = packet;
        m_hasHeldPkt = true;
        return;
    }

    // 意図的に「新しい方を先に、古い方を後から」処理して順序逆転を再現する
    accept(packet);
    accept(m_heldPkt);
    m_hasHeldPkt = false;
}