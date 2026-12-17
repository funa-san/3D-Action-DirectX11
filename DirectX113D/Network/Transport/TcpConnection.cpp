#include "Network/Transport/TcpConnection.h"
#include "NetworkPacket.h"

TcpConnection::TcpConnection()
    : m_socket(INVALID_SOCKET), m_isConnected(false)
{
    // TCPの受信バッファを事前に十分なサイズで確保しておく
    m_recvBuffer.reserve(4096);
}

TcpConnection::~TcpConnection()
{
    Disconnect();
}

bool TcpConnection::Connect(const std::string& ip, uint16_t port)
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

    // Nagleアルゴリズムを無効化する。
    BOOL noDelay = TRUE;
    if (setsockopt(m_socket, IPPROTO_TCP, TCP_NODELAY,
        reinterpret_cast<const char*>(&noDelay), sizeof(noDelay)) == SOCKET_ERROR)
    {
        // 致命的ではないため、警告だけ出して接続は続行する
        std::cout << "[TCP Warning] Failed to disable Nagle algorithm. Error: "
            << WSAGetLastError() << std::endl;
    }

    sockaddr_in serverAddr = {};
    serverAddr.sin_family = AF_INET;
    serverAddr.sin_port = htons(port);
    // 不正なIP文字列だと sin_addr が 0 のまま残り、原因の分かりにくい接続失敗になる
    if (inet_pton(AF_INET, ip.c_str(), &serverAddr.sin_addr) != 1)
    {
        std::cout << "[TCP Error] Invalid server IP address: " << ip << std::endl;
        Disconnect();
        return false;
    }

    std::cout << "[TCP] Connecting to Server..." << std::endl;

    // ノンブロッキング状態のため、接続要求を出して即座に処理が戻る
    connect(m_socket, (struct sockaddr*)&serverAddr, sizeof(serverAddr));

    // 接続の結果を select で最大 CONNECT_TIMEOUT_MS だけ待つ
    // この間はゲームループが止まる（オンラインのボタンを押した時の1回だけなので許容している）
    // 1秒だと、インターネット越しで最初の接続要求が1回落ちただけで失敗する（OS が送り直すのは約1秒後）。
    // WSL の中のサーバーへの最初の接続でも1秒を超えた。送り直しが1回間に合う長さにする
    constexpr long CONNECT_TIMEOUT_MS = 3000;

    fd_set writeSet;
    FD_ZERO(&writeSet);
    FD_SET(m_socket, &writeSet);

    fd_set errorSet;
    FD_ZERO(&errorSet);
    FD_SET(m_socket, &errorSet);

    timeval timeout;
    timeout.tv_sec = CONNECT_TIMEOUT_MS / 1000;
    timeout.tv_usec = (CONNECT_TIMEOUT_MS % 1000) * 1000;

    const int result = select(0, nullptr, &writeSet, &errorSet, &timeout);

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

void TcpConnection::Disconnect()
{
    // 接続状態に関わらず、確保済みのリソースはすべて解放する
    if (m_socket != INVALID_SOCKET)
    {
        closesocket(m_socket);
        m_socket = INVALID_SOCKET;
    }

    // 中途半端に残ったストリームを次回接続時に読み込まないよう、必ずクリアする
    m_recvBuffer.clear();

    // 前回接続で送りきれなかったデータを、新しい接続に混ぜないようにする
    m_sendBuffer.clear();

    if (m_isConnected)
    {
        m_isConnected = false;
        std::cout << "[TCP] Disconnected from Server." << std::endl;
    }

    // 接続に失敗した経路（m_isConnectedがfalse）でも必ず解放される
    m_winsock.Shutdown();
}

std::vector<std::vector<char>> TcpConnection::ReceivePackets()
{
    std::vector<std::vector<char>> completePackets;
    if (!m_isConnected || m_socket == INVALID_SOCKET) return completePackets;

    // 毎フレーム呼ばれるこの関数を、送信キューの再試行ポイントとしても使う
    if (!FlushSendBuffer()) return completePackets;

    // 切断を検知しても、それまでに届いていたパケットは取り出してから切断する
    // （サーバーは入室拒否の理由を送った直後に接続を閉じるため）
    const bool isAlive = ReceiveIntoBuffer();
    ExtractCompletePackets(completePackets);

    if (!isAlive) Disconnect();
    return completePackets;
}

bool TcpConnection::ReceiveIntoBuffer()
{
    char tempBuf[RECV_CHUNK_SIZE];

    // OSの受信バッファが空になるまで読み切る
    while (true)
    {
        const int bytesReceived = recv(m_socket, tempBuf, sizeof(tempBuf), 0);

        if (bytesReceived > 0)
        {
            m_recvBuffer.insert(m_recvBuffer.end(), tempBuf, tempBuf + bytesReceived);

            if (m_recvBuffer.size() > MAX_BUFFER_SIZE)
            {
                std::cout << "[TCP Error] Receive buffer overflow." << std::endl;
                return false;
            }
            continue;
        }

        // 相手が接続を閉じた
        if (bytesReceived == 0)
        {
            std::cout << "[TCP] Server closed the connection." << std::endl;
            return false;
        }

        const int error = WSAGetLastError();
        if (error == WSAEWOULDBLOCK) return true;

        std::cout << "[TCP Error] recv failed. Error: " << error << std::endl;
        return false;
    }
}

void TcpConnection::ExtractCompletePackets(std::vector<std::vector<char>>& outPackets)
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

bool TcpConnection::EnqueueAndFlush(const char* data, size_t size)
{
    if (!m_isConnected || m_socket == INVALID_SOCKET) return false;

    // 先にキューへ積む
    m_sendBuffer.insert(m_sendBuffer.end(), data, data + size);

    // 送信が滞ってキューが膨らみ続ける場合は異常事態とみなして切断する
    if (m_sendBuffer.size() > MAX_SEND_BUFFER_SIZE)
    {
        std::cout << "[TCP Error] Send buffer overflow. Disconnecting." << std::endl;
        Disconnect();
        return false;
    }

    return FlushSendBuffer();
}

bool TcpConnection::FlushSendBuffer()
{
    if (!m_isConnected || m_socket == INVALID_SOCKET) return false;
    if (m_sendBuffer.empty()) return true;

    size_t sentTotal = 0;

    while (sentTotal < m_sendBuffer.size())
    {
        const int remaining = static_cast<int>(m_sendBuffer.size() - sentTotal);
        const int sent = send(m_socket, m_sendBuffer.data() + sentTotal, remaining, 0);

        if (sent == SOCKET_ERROR)
        {
            const int error = WSAGetLastError();

            // OSの送信バッファが一杯なだけ。
            // 残りはキューに置いたまま、次フレームで再試行する
            if (error == WSAEWOULDBLOCK) break;

            std::cout << "[TCP Error] Failed to send packet. Error: " << error << std::endl;
            Disconnect();
            return false;
        }

        sentTotal += static_cast<size_t>(sent);
    }

    // 送り終えた分だけ先頭から削る（1回のeraseにまとめる）
    if (sentTotal > 0)
    {
        m_sendBuffer.erase(m_sendBuffer.begin(), m_sendBuffer.begin() + sentTotal);
    }

    return true;
}