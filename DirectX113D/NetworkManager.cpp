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
    // 最後に正常に受け取ったシーケンス番号を保持
    static uint32_t lastReceivedSeq = 0;

    // 新しいパケットかどうか判定
    if (packet.sequence > lastReceivedSeq)
    {
        lastReceivedSeq = packet.sequence;

        // TODO: ここで他車の座標や速度を更新する関数を呼ぶ
        return true;
    }
    else
    {
        // 順序逆転、または重複パケットの場合は破棄してログ出力
        std::cout << "[Network Warning] Dropped delayed packet! "
            << " ClientID: " << (int)packet.clientId
            << ", Seq: " << packet.sequence
            << " (Current Latest: " << lastReceivedSeq << ")" << std::endl;

        return false;
    }
}

bool NetworkManager::SendCarUpdate(const std::string& targetIP, uint16_t targetPort, PacketCarUpdate& packet)
{
    if (!m_isInitialized || m_socket == INVALID_SOCKET) return false;

    // パケットに最新の　シーケンス番号を刻印する
    m_outSequence++;
    packet.sequence = m_outSequence;

    // 宛先IPアドレスとポート番号の構造体をセットアップする
    sockaddr_in destAddr;
    destAddr.sin_family = AF_INET;
    destAddr.sin_port = htons(targetPort);
    inet_pton(AF_INET, targetIP.c_str(), &destAddr.sin_addr);

    // sendtoでパケットを投げる！
    int result = sendto(
        m_socket,
        (const char*)&packet,        // 送信するデータ（構造体の先頭アドレス）
        sizeof(PacketCarUpdate),     // 送信するサイズ（47バイト）
        0,                           // 特殊なフラグ
        (struct sockaddr*)&destAddr, // 宛先情報
        sizeof(destAddr)             // 宛先情報のサイズ
    );

    // 送信失敗時のエラーチェック
    if (result == SOCKET_ERROR)
    {
        return false;
    }

    return true;
}

void NetworkManager::ReceivePackets(std::vector<PacketCarUpdate>& outPackets)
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

		// 受信するパケットがない場合の処理
		if (bytesReceived == SOCKET_ERROR)
		{
			int error = WSAGetLastError();
			if (error == WSAEWOULDBLOCK)
			{
				// 受信するパケットがない場合はループを抜ける
				break;
			}
			else
			{
				std::cout << "[Network Error] recvfrom failed with error: " << error << "\n";
				break;
			}
		}

        // 届いたデータのサイズが設計した構造体のサイズと一致するかチェック
        if (bytesReceived == sizeof(PacketCarUpdate))
        {
			// 受信したバッファをPacketCarUpdate構造体に変換して処理する
            PacketCarUpdate* receivedPacket = reinterpret_cast<PacketCarUpdate*>(buffer);

			// 受信したパケットの順序を検証し、最新のパケットであればoutPacketsに追加する
            if (ProcessReceivedPacket(*receivedPacket))
            {
				// outPacketsに追加する
                outPackets.push_back(*receivedPacket);
            }
        }
    }
}
