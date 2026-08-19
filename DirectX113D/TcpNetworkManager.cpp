#include "TcpNetworkManager.h"
#include "NetworkPacket.h"

TcpNetworkManager::TcpNetworkManager()
    : m_socket(INVALID_SOCKET), m_isConnected(false)
{
    // TCPの受信バッファを事前に十分なサイズで確保しておく
    m_recvBuffer.reserve(4096);
}

TcpNetworkManager::~TcpNetworkManager()
{
    Disconnect();
}

bool TcpNetworkManager::Connect(const std::string& ip, uint16_t port)
{
    WSADATA wsaData;
    if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0) return false;

    m_socket = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (m_socket == INVALID_SOCKET)
    {
        WSACleanup();
        return false;
    }

    // ノンブロッキング接続のセットアップ
    u_long nonBlockingMode = 1;
    if (ioctlsocket(m_socket, FIONBIO, &nonBlockingMode) != 0)
    {
        std::cout << "[TCP Error] Failed to set non-blocking mode." << std::endl;
        Disconnect();
        return false;
    }

    sockaddr_in serverAddr = {};
    serverAddr.sin_family = AF_INET;
    serverAddr.sin_port = htons(port);
    inet_pton(AF_INET, ip.c_str(), &serverAddr.sin_addr);

    std::cout << "[TCP] Connecting to Server..." << std::endl;

    // ノンブロッキング状態のため、接続要求を出して即座に処理が戻る
    connect(m_socket, (struct sockaddr*)&serverAddr, sizeof(serverAddr));

    // ゲームのメインループを止めないために、
    // select関数を用いて最大50ミリ秒だけ接続結果を待つと
    fd_set writeSet;
    FD_ZERO(&writeSet);
    FD_SET(m_socket, &writeSet);

    fd_set errorSet;
    FD_ZERO(&errorSet);
    FD_SET(m_socket, &errorSet);

    timeval timeout;
    timeout.tv_sec = 0;
    timeout.tv_usec = 50000; // 50ミリ秒

    int result = select(0, nullptr, &writeSet, &errorSet, &timeout);

    // タイムアウト、またはエラーフラグが立った場合
    if (result <= 0 || FD_ISSET(m_socket, &errorSet))
    {
        std::cout << "[TCP Error] Server is not running or connection timed out." << std::endl;
        Disconnect();
        return false;
    }

    m_isConnected = true;
    std::cout << "[TCP] Successfully connected to Server!" << std::endl;
    return true;
}

void TcpNetworkManager::Disconnect()
{
    if (m_socket != INVALID_SOCKET)
    {
        closesocket(m_socket);
        m_socket = INVALID_SOCKET;
    }

    if (m_isConnected)
    {
        WSACleanup();
        m_isConnected = false;
        m_recvBuffer.clear();
        std::cout << "[TCP] Disconnected from Server." << std::endl;
    }
}

std::vector<std::vector<char>> TcpNetworkManager::ReceivePackets()
{
    std::vector<std::vector<char>> completePackets;
    if (!m_isConnected || m_socket == INVALID_SOCKET) return completePackets;

    char tempBuf[2048];
    int bytesReceived = recv(m_socket, tempBuf, sizeof(tempBuf), 0);

    if (bytesReceived == SOCKET_ERROR)
    {
        int error = WSAGetLastError();
        if (error != WSAEWOULDBLOCK) // WSAEWOULDBLOCKはまだデータが無いだけなので無視
        {
            std::cout << "[TCP Error] Disconnected. Error: " << error << std::endl;
            Disconnect();
        }
        return completePackets;
    }
    else if (bytesReceived > 0)
    {
        // 届いたデータを内部バッファの末尾に追加
        m_recvBuffer.insert(m_recvBuffer.end(), tempBuf, tempBuf + bytesReceived);
    }

    size_t readOffset = 0;

    // フレーミング処理
    // 未処理のバッファサイズがヘッダーサイズ以上残っている限りループ
    while (m_recvBuffer.size() - readOffset >= sizeof(PacketHeader))
    {
        // 【data()にreadOffsetを足すことで、常に次に読むべきパケットの先頭を正しく指す
        PacketHeader* header = reinterpret_cast<PacketHeader*>(m_recvBuffer.data() + readOffset);
        uint16_t requiredSize = header->packetSize;

        // 防御的プログラミング：パケットサイズが異常な場合はサーバー切断・攻撃とみなす
        if (requiredSize < sizeof(PacketHeader) || requiredSize > 4096)
        {
            std::cout << "[TCP Error] Invalid packet size detected." << std::endl;
            Disconnect();
            break;
        }

        // 1つのパケットの全データがまだ届ききっていなければ、次フレームに持ち越す
        if (m_recvBuffer.size() - readOffset < requiredSize) break;

        // 必要なサイズ分だけ切り出してリストに追加
        std::vector<char> packetData(
            m_recvBuffer.begin() + readOffset,
            m_recvBuffer.begin() + readOffset + requiredSize
        );
        completePackets.push_back(packetData);

        // 次のパケットを読むためにオフセットを進める
        readOffset += requiredSize;
    }

    // パケットを切り出し終わった後、処理済みの部分を1回だけ削除する\
    if (readOffset > 0)
    {
        m_recvBuffer.erase(m_recvBuffer.begin(), m_recvBuffer.begin() + readOffset);
    }

    return completePackets;
}