#include "NetworkManager.h"
#include <iostream>

NetworkManager::NetworkManager() : m_socket(INVALID_SOCKET), m_isInitialized(false), m_outSequence(0)
{
    m_clientSequences.fill(0); // 固定長配列をゼロクリア
}

NetworkManager::~NetworkManager()
{
    Release();
}

bool NetworkManager::Init(uint16_t port)
{
    WSADATA wsaData;
    if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0) return false;

    m_socket = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (m_socket == INVALID_SOCKET)
    {
        WSACleanup();
        return false;
    }

    sockaddr_in addr;
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    addr.sin_addr.s_addr = htonl(INADDR_ANY);

    if (bind(m_socket, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == SOCKET_ERROR)
    {
        Release();
        return false;
    }

    // ゲームループを停止させないため、ソケットをノンブロッキングモードに設定
    // これにより、recvfrom関数を呼んだ際にデータが届いていなくても即座に処理が戻るようになる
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
    if (m_isInitialized)
    {
        WSACleanup();
        m_isInitialized = false;
    }
}

bool NetworkManager::ProcessReceivedPacket(const PacketCarUpdate& packet)
{
    uint8_t id = packet.header.clientId;

    // クライアントID（0~255）をそのまま固定長配列(std::array)のインデックスとして使用することで、
    // メモリ確保ゼロ、かつ検索速度 O(1) でのシーケンスチェックを実現。
    if (m_clientSequences[id] == 0)
    {
        m_clientSequences[id] = packet.sequence;
        return true;
    }

    // シーケンス番号のオーバーフロー（一周回って0に戻る現象）を考慮し、符号付きで差分をとる
    int32_t sequenceDifference = static_cast<int32_t>(packet.sequence - m_clientSequences[id]);

    // 差分が正（新しく発行されたパケット）の場合のみ受理する
    if (sequenceDifference > 0)
    {
        m_clientSequences[id] = packet.sequence;
        return true;
    }

    // 遅延による古いパケット、または重複パケットは破棄（過去に巻き戻るバグを防止）
    return false;
}

void NetworkManager::ReceivePackets(std::vector<PacketCarUpdate>& outPackets, std::vector<PacketHitEvent>& outHitEvents, bool* outPingReceived)
{
    if (!m_isInitialized || m_socket == INVALID_SOCKET) return;

    char buffer[1024];
    sockaddr_in senderAddr;
    int senderAddrSize = sizeof(senderAddr);

    // ノンブロッキング設定のため、OSのバッファに溜まっているパケットをすべて回収するまでループする
    while (true)
    {
        int bytesReceived = recvfrom(m_socket, buffer, sizeof(buffer), 0, reinterpret_cast<sockaddr*>(&senderAddr), &senderAddrSize);

        // エラー、または受信すべきデータがもう無い場合はループを抜ける
        if (bytesReceived == SOCKET_ERROR)
        {
            int error = WSAGetLastError();
            if (error == WSAEWOULDBLOCK) break; // データが無い（正常な挙動）
            else break;
        }

        if (bytesReceived > 0)
        {
            // まず共通ヘッダーとして読み取り、パケットの種類を特定する
            PacketHeader* header = reinterpret_cast<PacketHeader*>(buffer);

            // 車両アップデートデータ（UDP/インゲーム用）
            if (header->type == PacketType::CarUpdate && bytesReceived == sizeof(PacketCarUpdate))
            {
                PacketCarUpdate* pkt = reinterpret_cast<PacketCarUpdate*>(buffer);
                if (m_simOutOfOrder)
                {
                    if (m_hasHeldPkt)
                    {
                        // 新しいパケットを先に処理する
                        if (ProcessReceivedPacket(*pkt)) outPackets.push_back(*pkt);
                        else m_discardedOldPackets++;

                        // 保留していた古いパケットを後から処理する
                        if (ProcessReceivedPacket(m_heldPkt)) outPackets.push_back(m_heldPkt);
                        else m_discardedOldPackets++;

                        m_hasHeldPkt = false;
                    }
                    else
                    {
                        // 最初のパケットは保留して次を待つ
                        m_heldPkt = *pkt;
                        m_hasHeldPkt = true;
                    }
                }
                else
                {
                    // 通常の処理
                    if (ProcessReceivedPacket(*pkt)) outPackets.push_back(*pkt);
                    else m_discardedOldPackets++; // 遅延による自然な逆転があった場合のカウント
                }
            }
            // 攻撃（ヒットイベント）データ
            else if (header->type == PacketType::HitEvent && bytesReceived == sizeof(PacketHitEvent))
            {
                outHitEvents.push_back(*reinterpret_cast<PacketHitEvent*>(buffer));
            }
            // Pingパケットを受信した場合
            else if (header->type == PacketType::Ping)
            {
                if (outPingReceived) *outPingReceived = true;
            }
        }
    }
}