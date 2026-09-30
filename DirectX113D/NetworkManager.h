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
    std::vector<PacketCarUpdate> carUpdates; ///< 順序検証に合格した座標更新
    std::vector<PacketPing>      pings;      ///< Pingの応答
    int datagramCount = 0;                   ///< 届いたデータグラムの総数（生存確認用）
    size_t receivedBytes = 0;                ///< 届いたバイト数の合計（捨てたものも含む。帯域の計測用）

    /// @brief 確保済みの領域を残したまま空にする（毎フレーム使い回すため）
    void Clear()
    {
        carUpdates.clear();
        pings.clear();
        datagramCount = 0;
        receivedBytes = 0;
    }
};

class NetworkManager
{
private:
    // 1つのUDPデータグラムとして受け付ける最大サイズ
    static constexpr int MAX_DATAGRAM_SIZE = 1024;

    // 1フレームで処理するデータグラム数の上限
    static constexpr int MAX_DATAGRAMS_PER_FRAME = 256;

    // Winsockの初期化・解放をRAIIで管理する
    WinsockScope m_winsock;

    SOCKET m_socket;
    bool m_isInitialized;
    uint32_t m_outSequence;

    uint32_t m_sessionToken = NO_SESSION_TOKEN; ///< 入室時にサーバーから渡されたトークン（UDPで本人だと示す）
    bool m_corruptNextToken = false;            ///< 不正対策の確認用：次の1回だけ違うトークンで送る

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
    int  m_malformedPackets = 0;        ///< サイズ不整合で破棄したパケットのカウント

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

    /**
     * @brief UDPソケットを作り、サーバーへ connect する
     */
    bool Init(const std::string& serverIp, uint16_t serverPort);
    void Release();

    // --- 順序検証の動作確認用（デバッグUIからのみ使用する） ---
    void SetOutOfOrderSimulation(bool enabled) 
    {
        // 切った時は、預かり中の1件を捨てる
        m_simOutOfOrder = enabled; 
        if (!enabled) m_hasHeldPkt = false;
    }
    bool IsOutOfOrderSimulation() const { return m_simOutOfOrder; }
    int  GetDiscardedPacketCount() const { return m_discardedOldPackets; }
    void ResetDiscardedPacketCount() { m_discardedOldPackets = 0; }
    int  GetMalformedPacketCount() const { return m_malformedPackets; }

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
     * @brief 入室時にサーバーから渡されたトークンを覚える（以後のUDPに自動で載る）
     * @param token サーバーが決めたトークン
     */
    void SetSessionToken(uint32_t token) { m_sessionToken = token; }

    /// @brief 不正対策の確認用に、次に送るUDPだけ違うトークンにする（デバッグUIからのみ使用する）
    void CorruptNextSessionTokenForTest() { m_corruptNextToken = true; }

    /**
     * @brief パケットをサーバーへUDPで送信する
     * @details PacketCarUpdate には連番を、トークンの欄があるパケットには入室時のトークンを自動で付与します。
     */
    template <typename T>
    bool SendPacket(T packet)
    {
        static_assert(std::is_trivially_copyable_v<T>, "Only trivially copyable types can be sent over network.");
        if (!m_isInitialized) return false;

        if constexpr (std::is_same_v<T, PacketCarUpdate>)
        {
            packet.sequence = ++m_outSequence;
        }

        // UDPは送信元を偽れるので、入室時にTCPで本人にだけ渡されたトークンを載せて本人だと示す
        if constexpr (requires { packet.sessionToken; })
        {
            packet.sessionToken = m_sessionToken;

            // 不正対策の確認用に、1回だけ違うトークンにする（サーバーが弾くことを確かめる）
            if (m_corruptNextToken)
            {
                packet.sessionToken ^= 0xA5A5A5A5u;
                m_corruptNextToken = false;
            }
        }

        // connect 済みなので宛先の指定は不要
        const int result = send(m_socket, reinterpret_cast<const char*>(&packet), sizeof(T), 0);
        return result != SOCKET_ERROR;
    }

    /**
     * @brief ソケットのOSバッファに届いているすべてのUDPパケットを一括受信する
     * @param out 受信結果（座標更新・ヒットイベント・Ping応答の有無）
     */
    void ReceivePackets(ReceivedPackets& out);
};