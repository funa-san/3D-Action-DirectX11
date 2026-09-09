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

bool NetworkManager::Init(uint16_t port)
{
    // ロビーへ入り直すたびにInitが呼ばれるため、
    // 前回のソケットを閉じずに作り直すとハンドルがリークする
    Release();

    // Winsockの初期化はRAIIオブジェクトに任せる
    // これ以降どの経路でreturnしても、解放漏れは発生しない
    if (!m_winsock.Startup()) return false;

    m_socket = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (m_socket == INVALID_SOCKET)
    {
        Release();
        return false;
    }

    sockaddr_in addr = {};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    addr.sin_addr.s_addr = htonl(INADDR_ANY);

    if (bind(m_socket, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == SOCKET_ERROR)
    {
        Release();
        return false;
    }

    // ゲームループを停止させないため、ソケットをノンブロッキングモードに設定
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
    if (!m_isInitialized || m_socket == INVALID_SOCKET) return;

    char buffer[MAX_DATAGRAM_SIZE];
    sockaddr_in senderAddr;
    int senderAddrSize = sizeof(senderAddr);

    // ノンブロッキング設定のため、OSのバッファに溜まっているパケットをすべて回収するまでループする
    while (true)
    {
        int bytesReceived = recvfrom(m_socket, buffer, sizeof(buffer), 0,
            reinterpret_cast<sockaddr*>(&senderAddr), &senderAddrSize);

        if (bytesReceived == SOCKET_ERROR)
        {
            const int error = WSAGetLastError();

            // データが無いだけなので正常終了
            if (error == WSAEWOULDBLOCK) break;

            // 送信先が起動していない場合、UDPでもICMP経由でこのエラーが返る
            // 1件分の通知に過ぎないので受信ループは継続する
            // （ここで抜けると、後ろに並んでいる正常なパケットまで次フレーム送りになる）
            if (error == WSAECONNRESET) continue;

            std::cout << "[UDP Error] recvfrom failed. Error: " << error << std::endl;
            break;
        }

        DispatchDatagram(buffer, static_cast<size_t>(bytesReceived), out);
    }
}

void NetworkManager::DispatchDatagram(const char* data, size_t size, ReceivedPackets& out)
{
    // UDPは誰でも任意のバイト列を送れるため、
    // まずヘッダー分の長さがあるかを検証してから型として解釈する
    PacketHeader header;
    if (!TryParsePacket(data, size, header)) return;

    switch (header.type)
    {
        // 車両アップデートデータ（インゲーム用）
    case PacketType::CarUpdate:
    {
        PacketCarUpdate packet;
        if (TryParsePacket(data, size, packet))
        {
            HandleCarUpdate(packet, out.carUpdates);
        }
        break;
    }
    // 攻撃（ヒットイベント）データ
    case PacketType::HitEvent:
    {
        PacketHitEvent hitEvent;
        if (TryParsePacket(data, size, hitEvent))
        {
            out.hitEvents.push_back(hitEvent);
        }
        break;
    }
    // Pingのエコーが返ってきた場合
    case PacketType::Ping:
        out.pingReceived = true;
        break;

    default:
        // 未知の種別は無視する
        // 将来サーバーがパケットを追加しても、古いクライアントが壊れないようにするため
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