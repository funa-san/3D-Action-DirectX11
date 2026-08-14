#include "NetworkManager.h"
#include <iostream>

NetworkManager::NetworkManager() : m_socket(INVALID_SOCKET), m_isInitialized(false), m_outSequence(0)
{
}

NetworkManager::~NetworkManager()
{
    Release();
}

bool NetworkManager::Init(uint16_t port)
{
    // Winsockの初期化
    WSADATA wsaData;
    if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0)
    {
        std::cout << "[Network Error] WSAStartup failed." << std::endl;
        return false;
    }

    // UDPソケットの作成
    m_socket = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (m_socket == INVALID_SOCKET)
    {
        std::cout << "[Network Error] Failed to create socket." << std::endl;
        WSACleanup();
        return false;
    }

    // ソケットにポート番号を割り当てる
    sockaddr_in addr;
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    addr.sin_addr.s_addr = htonl(INADDR_ANY); // どのIPからのデータも受け付ける

    if (bind(m_socket, (struct sockaddr*)&addr, sizeof(addr)) == SOCKET_ERROR)
    {
        std::cout << "[Network Error] Bind failed. Port " << port << " might be in use." << std::endl;
        Release();
        return false;
    }

    // ==========================================
    // ソケットを「ノンブロッキングモード」に設定する
    // ==========================================
    u_long nonBlockingMode = 1;
    if (ioctlsocket(m_socket, FIONBIO, &nonBlockingMode) != 0)
    {
        std::cout << "[Network Error] Failed to set non-blocking mode."<< std::endl;
        Release();
        return false;
    }

    m_isInitialized = true;
    std::cout << "[Network] Successfully initialized UDP socket on port." << port << std::endl;
    return true;
}

void NetworkManager::Release()
{
    if (m_socket != INVALID_SOCKET)
    {
        closesocket(m_socket);
        m_socket = INVALID_SOCKET;
    }

    if (m_isInitialized)
    {
        WSACleanup();
        m_isInitialized = false;
        std::cout << "[Network] Winsock cleaned up." << std::endl;
    }
}

bool NetworkManager::ProcessReceivedPacket(const PacketCarUpdate& packet)
{
    uint8_t id = packet.header.clientId;

    // 初めて通信する相手の場合
    if (m_clientSequences.find(id) == m_clientSequences.end() || m_clientSequences[id] == 0)
    {
        m_clientSequences[id] = packet.sequence;
        return true;
    }

    // オーバーフロー（ラップアラウンド）を考慮したシーケンス比較
    int32_t sequenceDifference = static_cast<int32_t>(packet.sequence - m_clientSequences[id]);

    // 差分が正（新しいパケット）の場合のみ処理する
    if (sequenceDifference > 0)
    {
        m_clientSequences[id] = packet.sequence;
        return true;
    }
    else
    {
        // 差分が負（古いパケット）、または0（重複パケット）の場合は破棄
        return false;
    }
}

void NetworkManager::ReceivePackets(std::vector<PacketCarUpdate>& outPackets, std::vector<PacketHitEvent>& outHitEvents)
{
    if (!m_isInitialized || m_socket == INVALID_SOCKET) return;

    char buffer[1024]; // パケットを受け取るための一時的な箱
    sockaddr_in senderAddr;
    int senderAddrSize = sizeof(senderAddr);

    // 1フレームの間に複数のパケットが届いている可能性があるので空になるまでループして全部取る
    while (true)
    {
        // ソケットを除いてパケットを取り出す
        int bytesReceived = recvfrom(
            m_socket,
            buffer,
            sizeof(buffer),
            0,
            (struct sockaddr*)&senderAddr,
            &senderAddrSize
        );

        // 受信するパケットがない場合のエラー処理
        if (bytesReceived == SOCKET_ERROR)
        {
            int error = WSAGetLastError();
            if (error == WSAEWOULDBLOCK) break; // 受信するパケットがない場合はループを抜ける
            else
            {
                std::cout << "[Network Error] recvfrom failed with error: " << error << "\n";
                break;
            }
        }

        if (bytesReceived > 0)
        {
            // まず共通ヘッダーとして読み取り、種類を判定する
            PacketHeader* header = reinterpret_cast<PacketHeader*>(buffer);

            if (header->type == PacketType::CarUpdate && bytesReceived == sizeof(PacketCarUpdate))
            {
                PacketCarUpdate* pkt = reinterpret_cast<PacketCarUpdate*>(buffer);
                if (ProcessReceivedPacket(*pkt)) outPackets.push_back(*pkt);
            }
            else if (header->type == PacketType::HitEvent && bytesReceived == sizeof(PacketHitEvent))
            {
                outHitEvents.push_back(*reinterpret_cast<PacketHitEvent*>(buffer));
            }
        }
    }
}