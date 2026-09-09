/**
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
#include "WinsockScope.h"

#pragma comment(lib, "ws2_32.lib")

 /**
  * @struct ReceivedPackets
  * @brief 1フレーム分のUDP受信結果をまとめた構造体
  * @details
  * 出力引数を複数並べる方式は、呼び出し側が順序を取り違えても気づけません。
  * 受け取るものを1つの型に集約し、何が返るのかを名前で分かるようにしています。
  */
struct ReceivedPackets
{
    std::vector<PacketCarUpdate> carUpdates;  ///< 順序検証に合格した座標更新
    std::vector<PacketHitEvent>  hitEvents;   ///< 衝突イベント
    bool pingReceived = false;                ///< Pingのエコーが返ってきたか
};

class NetworkManager
{
private:
    // 1つのUDPデータグラムとして受け付ける最大サイズ
    static constexpr int MAX_DATAGRAM_SIZE = 1024;

    // Winsockの初期化・解放をRAIIで管理する
    WinsockScope m_winsock;

    SOCKET m_socket;
    bool m_isInitialized;
    uint32_t m_outSequence;

    // メモリの断片化を防ぎ、O(1)で高速アクセスするための固定長配列
    std::array<uint32_t, 256> m_clientSequences;

    // シーケンス番号を一度でも受け取ったかどうか
    // 「値が0か」で初回判定をすると、IDが再割り当てされた際に
    // 新しいプレイヤーのパケットを「過去のもの」と誤判定してしまう
    std::array<bool, 256> m_hasSequence;

    bool m_hasHeldPkt = false;          ///< パケット保留フラグ
    PacketCarUpdate m_heldPkt;          ///< 保留中の古いパケット

    bool m_simOutOfOrder = false;       ///< 順序逆転シミュレーションのON/OFF
    int  m_discardedOldPackets = 0;     ///< 破棄した過去パケットのカウント

    /**
     * @brief 受信した1つのデータグラムを、種類ごとの処理へ振り分ける
     * @param data 受信バッファの先頭
     * @param size 実際に受信したバイト数
     * @param out 受信結果の格納先
     */
    void DispatchDatagram(const char* data, size_t size, ReceivedPackets& out);

    /**
     * @brief 座標更新パケットを順序検証し、必要なら順序逆転シミュレーションを適用する
     */
    void HandleCarUpdate(const PacketCarUpdate& packet, std::vector<PacketCarUpdate>& out);

public:
    NetworkManager();
    ~NetworkManager();

    bool Init(uint16_t port);
    void Release();

    // --- 順序検証の動作確認用（デバッグUIからのみ使用する） ---
    void SetOutOfOrderSimulation(bool enabled) { m_simOutOfOrder = enabled; }
    bool IsOutOfOrderSimulation() const { return m_simOutOfOrder; }
    int  GetDiscardedPacketCount() const { return m_discardedOldPackets; }
    void ResetDiscardedPacketCount() { m_discardedOldPackets = 0; }

    /**
     * @brief 受信したUDPパケットの順序（シーケンス）を検証する
     * @details UDP特有の「古いパケットが遅れて届く」問題を防ぐため、シーケンス番号の差分を計算します。
     * @param packet 受信した車両アップデートパケット
     * @return true パケットが最新であり受理された場合 / false 過去のパケットとして破棄された場合
     */
    bool ProcessReceivedPacket(const PacketCarUpdate& packet);

    /**
     * @brief 指定クライアントのシーケンス履歴を破棄する
     * @details
     * 退出したプレイヤーのIDが別のプレイヤーへ再割り当てされた場合に呼びます。
     * 古い履歴が残っていると、新しいプレイヤーのパケットが
     * 「遅れて届いた過去のパケット」と誤判定されて全て捨てられます。
     */
    void ResetClientSequence(uint8_t id);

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

        sockaddr_in destAddr = {};
        destAddr.sin_family = AF_INET;
        destAddr.sin_port = htons(targetPort);
        inet_pton(AF_INET, targetIP.c_str(), &destAddr.sin_addr);

        int result = sendto(m_socket, reinterpret_cast<const char*>(&packet), sizeof(T), 0, (struct sockaddr*)&destAddr, sizeof(destAddr));
        return (result != SOCKET_ERROR);
    }

    /**
     * @brief ソケットのOSバッファに届いているすべてのUDPパケットを一括受信する
     * @param out 受信結果（座標更新・ヒットイベント・Ping応答の有無）
     */
    void ReceivePackets(ReceivedPackets& out);
};