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
    // Winsockの初期化はRAIIオブジェクトに任せる
    // 接続に失敗してもデストラクタ側で確実に解放されるため、参照カウントが残らない
    if (!m_winsock.Startup()) return false;

    m_socket = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (m_socket == INVALID_SOCKET)
    {
        Disconnect();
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
    // select関数を用いて最大50ミリ秒だけ接続結果を待つ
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
    // 接続状態に関わらず、確保済みのリソースはすべて解放する
    if (m_socket != INVALID_SOCKET)
    {
        closesocket(m_socket);
        m_socket = INVALID_SOCKET;
    }

    // 中途半端に残ったストリームを次回接続時に読み込まないよう、必ずクリアする
    m_recvBuffer.clear();

    if (m_isConnected)
    {
        m_isConnected = false;
        std::cout << "[TCP] Disconnected from Server." << std::endl;
    }

    // 接続に失敗した経路（m_isConnectedがfalse）でも必ず解放される
    m_winsock.Shutdown();
}

std::vector<std::vector<char>> TcpNetworkManager::ReceivePackets()
{
    std::vector<std::vector<char>> completePackets;
    if (!m_isConnected || m_socket == INVALID_SOCKET) return completePackets;

    // ソケットから読む処理とパケットへ切り分ける処理を分離している
    // 前者は通信レイヤ、後者はプロトコルレイヤの責務
    if (!ReceiveIntoBuffer()) return completePackets;

    ExtractCompletePackets(completePackets);
    return completePackets;
}

bool TcpNetworkManager::ReceiveIntoBuffer()
{
    char tempBuf[RECV_CHUNK_SIZE];

    // OSの受信バッファが空(WSAEWOULDBLOCK)になるまで読み切る
    while (true)
    {
        int bytesReceived = recv(m_socket, tempBuf, sizeof(tempBuf), 0);

        // 通常のデータ受信
        if (bytesReceived > 0)
        {
            // 届いたデータを内部バッファの末尾に追加
            m_recvBuffer.insert(m_recvBuffer.end(), tempBuf, tempBuf + bytesReceived);

            // 想定を超えて溜まり続けている場合は異常事態とみなして切断する
            if (m_recvBuffer.size() > MAX_BUFFER_SIZE)
            {
                std::cout << "[TCP Error] Receive buffer overflow. Disconnecting." << std::endl;
                Disconnect();
                return false;
            }
            continue;
        }

        // recvが0を返すのは相手が正常に接続を閉じたという意味
        if (bytesReceived == 0)
        {
            std::cout << "[TCP] Server closed the connection." << std::endl;
            Disconnect();
            return false;
        }

        const int error = WSAGetLastError();

        // WSAEWOULDBLOCKはまだデータが無いだけなので正常終了
        if (error == WSAEWOULDBLOCK) return true;

        std::cout << "[TCP Error] Disconnected. Error: " << error << std::endl;
        Disconnect();
        return false;
    }
}

void TcpNetworkManager::ExtractCompletePackets(std::vector<std::vector<char>>& outPackets)
{
    size_t readOffset = 0;

    // フレーミング処理
    // 未処理のバッファサイズがヘッダーサイズ以上残っている限りループ
    while (m_recvBuffer.size() - readOffset >= sizeof(PacketHeader))
    {
        // data()にreadOffsetを足すことで、常に次に読むべきパケットの先頭を正しく指す
        const PacketHeader* header =
            reinterpret_cast<const PacketHeader*>(m_recvBuffer.data() + readOffset);
        const uint16_t requiredSize = header->packetSize;

        // 防御的プログラミング：パケットサイズが異常な場合は不正データとみなす
        if (requiredSize < sizeof(PacketHeader) || requiredSize > MAX_PACKET_SIZE)
        {
            std::cout << "[TCP Error] Invalid packet size detected: " << requiredSize << std::endl;

            // Disconnect()内でバッファがクリアされるため、
            // この後にeraseを実行すると範囲外アクセスになる。必ずreturnで抜けること
            Disconnect();
            return;
        }

        // 1つのパケットの全データがまだ届ききっていなければ、次フレームに持ち越す
        if (m_recvBuffer.size() - readOffset < requiredSize) break;

        // 必要なサイズ分だけ切り出してリストに追加
        outPackets.emplace_back(
            m_recvBuffer.begin() + readOffset,
            m_recvBuffer.begin() + readOffset + requiredSize
        );

        // 次のパケットを読むためにオフセットを進める
        readOffset += requiredSize;
    }

    // パケットを切り出し終わった後、処理済みの部分を1回だけまとめて削除する
    if (readOffset > 0)
    {
        m_recvBuffer.erase(m_recvBuffer.begin(), m_recvBuffer.begin() + readOffset);
    }
}