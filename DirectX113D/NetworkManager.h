/**
 * @file NetworkManager.h
 * @brief UDPソケット通信とリアルタイムパケットの送受信を管理するクラス
 * @details
 * リアルタイム性を最優先するため、到達保証や順序保証のないUDPを使用します。
 * パケットの順序逆転や遅延に対処するため、シーケンス番号を用いた独自の新旧判定機構を備えています。
 */
#pragma once
#include <winsock2.h>
#include <ws2tcpip.h>
#include <cstdint>
#include <string>
#include <vector>
#include <array>
#include <type_traits>

#include "NetworkPacket.h"

#pragma comment(lib, "ws2_32.lib")

class NetworkManager
{
private:
    SOCKET m_socket;
    bool m_isInitialized;
    uint32_t m_outSequence;

    // メモリの断片化を防ぎ、O(1)で高速アクセスするための固定長配列
    std::array<uint32_t, 256> m_clientSequences;

    bool m_hasHeldPkt = false;          // パケット保留フラグ
    PacketCarUpdate m_heldPkt;          // 保留中の古いパケット

public:

    bool m_simOutOfOrder = false;       // 順序逆転シミュレーションのON/OFF
    int m_discardedOldPackets = 0;      // 破棄した過去パケットのカウント

    NetworkManager();
    ~NetworkManager();

    bool Init(uint16_t port);
    void Release();

    /**
     * @brief 受信したUDPパケットの順序（シーケンス）を検証する
     * @details UDP特有の「古いパケットが遅れて届く」問題を防ぐため、シーケンス番号の差分を計算します。
     * @param packet 受信した車両アップデートパケット
     * @return true パケットが最新であり受理された場合 / false 過去のパケットとして破棄された場合
     */
    bool ProcessReceivedPacket(const PacketCarUpdate& packet);

    /**
     * @brief 任意のパケット構造体をUDPで送信するテンプレート関数
     * @details PacketCarUpdate型の場合は、内部で自動的にシーケンス番号をインクリメントして付与します。
     */
    template <typename T>
    bool SendPacket(const std::string& targetIP, uint16_t targetPort, T packet)
    {
        if (!m_isInitialized || m_socket == INVALID_SOCKET) return false;

        // ネットワーク越しに安全にバイナリ送信できるPOD型のみを許可
        static_assert(std::is_trivially_copyable<T>::value, "Only trivially copyable types can be sent over network.");

        if constexpr (std::is_same_v<T, PacketCarUpdate>)
        {
            packet.sequence = ++m_outSequence;
        }

        sockaddr_in destAddr;
        destAddr.sin_family = AF_INET;
        destAddr.sin_port = htons(targetPort);
        inet_pton(AF_INET, targetIP.c_str(), &destAddr.sin_addr);

        int result = sendto(m_socket, reinterpret_cast<const char*>(&packet), sizeof(T), 0, (struct sockaddr*)&destAddr, sizeof(destAddr));
        return (result != SOCKET_ERROR);
    }

    /**
     * @brief ソケットのOSバッファに届いているすべてのUDPパケットを一括受信する
     * @param outPackets 受信して順序検証に合格した座標更新パケットのリスト
     * @param outHitEvents 受信した衝突イベントパケットのリスト
     * @param Pingを受信したかどうか
     */
    void ReceivePackets(std::vector<PacketCarUpdate>& outPackets, std::vector<PacketHitEvent>& outHitEvents, bool* outPingReceived = nullptr);
};