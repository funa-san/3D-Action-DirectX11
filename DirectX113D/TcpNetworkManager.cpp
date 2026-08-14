#include "TcpNetworkManager.h"
#include "NetworkPacket.h"

TcpNetworkManager::TcpNetworkManager()
    : m_socket(INVALID_SOCKET), m_isConnected(false)
{
}

TcpNetworkManager::~TcpNetworkManager()
{
    Disconnect();
}

bool TcpNetworkManager::Connect(const std::string& ip, uint16_t port)
{
    // Winsockの初期化（複数回呼ばれても内部でカウントされるので安全です）
    WSADATA wsaData;
    if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0)
    {
        return false;
    }

    // TCPソケットの作成 (SOCK_STREAMがTCPの証拠)
    m_socket = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (m_socket == INVALID_SOCKET)
    {
        WSACleanup();
        return false;
    }

    // connect() を呼ぶ前にノンブロッキングモードにする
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

    // ノンブロッキングなので、接続進行中として即座に次の行へ進む
    connect(m_socket, (struct sockaddr*)&serverAddr, sizeof(serverAddr));

    // select() を使って、画面が固まらない程度の時間だけ接続を待つ
    fd_set writeSet;
    FD_ZERO(&writeSet);
    FD_SET(m_socket, &writeSet); // 接続成功を監視

    fd_set errorSet;
    FD_ZERO(&errorSet);
    FD_SET(m_socket, &errorSet); // 接続失敗を監視

    timeval timeout;
    timeout.tv_sec = 0;
    timeout.tv_usec = 50000; // 50,000マイクロ秒 ＝ 50ミリ秒

    // ソケットの状態変化を待つ
    int result = select(0, nullptr, &writeSet, &errorSet, &timeout);

    // タイムアウトまたは errorSetにフラグが立った場合
    if (result <= 0 || FD_ISSET(m_socket, &errorSet))
    {
        std::cout << "[TCP Error] Server is not running or connection timed out." << std::endl;
        Disconnect();
        return false; // 接続失敗として扱い、メインループにすぐ処理を返す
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
        if (error != WSAEWOULDBLOCK)
        {
            std::cout << "[TCP Error] Disconnected. Error: " << error << std::endl;
            Disconnect();
        }
        return completePackets;
    }
    else if (bytesReceived > 0)
    {
        // 届いたデータを内部バッファの末尾に追加する
        m_recvBuffer.insert(m_recvBuffer.end(), tempBuf, tempBuf + bytesReceived);
    }

    size_t readOffset = 0; // 読み込み済みの位置を追跡する

    // フレーミング処理
    while (m_recvBuffer.size() >= sizeof(PacketHeader))
    {
        PacketHeader* header = reinterpret_cast<PacketHeader*>(m_recvBuffer.data());
        uint16_t requiredSize = header->packetSize;

        // 防御的プログラミング
        if (requiredSize < sizeof(PacketHeader) || requiredSize > 4096)
        {
            std::cout << "[TCP Error] Invalid packet size detected." << std::endl;
            Disconnect();
            break;
        }

        // 必要なサイズ分がまだ届いていなければ待つ
        if (m_recvBuffer.size() - readOffset < requiredSize) break;

        // 1パケット分として切り出してリストに追加
        std::vector<char> packetData(
            m_recvBuffer.begin() + readOffset,
            m_recvBuffer.begin() + readOffset + requiredSize
        );
        completePackets.push_back(packetData);

        // オフセットを進める
        readOffset += requiredSize;
    }

    // パケットを切り出し終わった後、処理済みの部分を1回だけ削除する
    if (readOffset > 0)
    {
        m_recvBuffer.erase(m_recvBuffer.begin(), m_recvBuffer.begin() + readOffset);
    }

    return completePackets;
}