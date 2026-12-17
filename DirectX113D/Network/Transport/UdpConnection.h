/**
 * @brief UDPソケット通信とリアルタイムパケットの送受信を管理するクラス
 * @details
 * リアルタイム性を最優先するため、到達保証や順序保証のないUDPを使用します。
 * ここで確かめるのは長さとサイズだけです。遅れて届いた古いパケットを捨てる判定は、
 * 反映する直前に RemoteCarSync で1回だけ行います（判定を2か所に置くと、片方の消し忘れがバグになるため）。
 */
#pragma once
#include "NetworkPacket.h"
#include "Network/Transport/WinsockScope.h"

#include <winsock2.h>
#include <ws2tcpip.h>
#include <cstdint>
#include <string>
#include <vector>
#include <type_traits>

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
    std::vector<PacketCarUpdate> carUpdates; ///< 届いた座標更新（届いた順。新旧の判定は反映する直前に行う）
    std::vector<PacketPing>      pings;      ///< Pingの応答
    std::vector<std::vector<char>> reliable; ///< RUDP のデータグラム（形は確かめてある。番号と確認の処理は ServerConnection）
    int datagramCount = 0;                   ///< 届いたデータグラムの総数（生存確認用）
    size_t receivedBytes = 0;                ///< 届いたバイト数の合計（捨てたものも含む。帯域の計測用）

    /// @brief 確保済みの領域を残したまま空にする（毎フレーム使い回すため）
    void Clear()
    {
        carUpdates.clear();
        pings.clear();
        reliable.clear();
        datagramCount = 0;
        receivedBytes = 0;
    }
};

class UdpConnection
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
    uint32_t m_outSequence; ///< 送る座標に付ける連番（受け手が新旧の判定に使う）

    uint32_t m_sessionToken = NO_SESSION_TOKEN; ///< 入室時にサーバーから渡されたトークン（UDPで本人だと示す）
    bool m_corruptNextToken = false;            ///< 不正対策の確認用：次の1回だけ違うトークンで送る

    int m_malformedPackets = 0; ///< サイズ不整合で破棄したパケットのカウント

    /**
     * @brief 受信した1つのデータグラムを、種類ごとの処理へ振り分ける
     * @param data 受信バッファの先頭
     * @param size 実際に受信したバイト数
     * @param out 受信結果の格納先
     */
    void DispatchDatagram(const char* data, size_t size, ReceivedPackets& out);

public:
    UdpConnection();
    ~UdpConnection();

    /**
     * @brief UDPソケットを作り、サーバーへ connect する
     */
    bool Init(const std::string& serverIp, uint16_t serverPort);
    void Release();

    /// @brief サイズが合わずに捨てたパケットの数（デバッグUIの表示用）
    int GetMalformedPacketCount() const { return m_malformedPackets; }

    /**
     * @brief 入室時にサーバーから渡されたトークンを覚える（以後のUDPに自動で載る）
     * @param token サーバーが決めたトークン
     */
    void SetSessionToken(uint32_t token) { m_sessionToken = token; }

    /// @brief 不正対策の確認用に、次に送るUDPだけ違うトークンにする（デバッグUIからのみ使用する）
    void CorruptNextSessionTokenForTest() { m_corruptNextToken = true; }

    /**
     * @brief 座標の連番を1つ進める（送らずに捨てた座標の分）
     * @details 悪い回線の再現（bot）は送る前に座標を捨てるので、そのままでは連番が抜けず、受け手がロスに気づけない。
     * 本物の回線は連番を付けた後で落とすので、番号だけ進めて同じ見え方にする
     */
    void SkipCarSequence() { ++m_outSequence; }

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
     * @brief 組み立て済みのバイト列を送る（RUDP のように長さが決まっていないパケット用）
     * @details 入室時のトークンを、ヘッダーの直後（UDP のパケットで決まった位置）に書き込んでから送る
     * @param bytes 送るパケット（ヘッダーとトークンの欄から始まること）
     */
    bool SendBytesWithToken(std::vector<char> bytes);

    /**
     * @brief ソケットのOSバッファに届いているすべてのUDPパケットを一括受信する
     * @param out 受信結果（座標更新・Pingの応答・届いた数とバイト数）
     */
    void ReceivePackets(ReceivedPackets& out);
};