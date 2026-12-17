/**
 * @file ServerSockets.h
 * @brief サーバーの窓口（ソケットの始まりと終わり、UDP のソケット・TCP の待ち受けソケット）を開けて閉じる
 * @details
 * ソケットの初期化と細かい設定はここに閉じ込める。
 * ほかのクラスは「新しい接続を受け取る」「UDP を1件読む・送る」だけを頼む。
 * Windows と Linux の違いは SocketPlatform.h が吸収する
 */
#pragma once
#include "Connection/SocketPlatform.h"
#include <cstdint>

class ServerSockets
{
public:
    /// @brief UDP を1件読んだ結果
    enum class ReceiveResult
    {
        Received, ///< 1件読めた
        Empty,    ///< もう届いていない
        Skipped,  ///< この1件は読めなかった（相手が落ちた・大きすぎる）。続きは読める
        Failed,   ///< それ以外のエラー（このティックは読むのをやめる）
    };

    ServerSockets() = default;
    ~ServerSockets() { Close(); }

    // ソケットを持っているのでコピーしない（2つが同じソケットを閉じてしまう）
    ServerSockets(const ServerSockets&) = delete;
    ServerSockets& operator=(const ServerSockets&) = delete;

    /**
     * @brief ソケットを使い始め、UDP と TCP の待ち受けを開く
     * @param port 待ち受けるポート（TCP と UDP で同じ番号）
     * @return 開けたら true
     */
    bool Open(uint16_t port);

    /// @brief すべてのソケットを閉じ、ソケットを使い終える（何度呼んでもよい）
    void Close();

    SOCKET GetListenSocket() const { return m_tcpListenSocket; } ///< TCP の待ち受け（select で見張る）
    SOCKET GetUdpSocket() const { return m_udpSocket; }          ///< UDP（select で見張る）

    /**
     * @brief 新しい TCP 接続を受け取る
     * @details 1人の遅れでサーバー全体が止まらないよう非ブロッキングにし、小さなパケットをすぐ送る設定にしてから渡す
     * @param outPeerIpV4 相手の IPv4 アドレス（UDP の本人確認に使う）
     * @return 受け取ったソケット（無い・設定に失敗した時は INVALID_SOCKET）
     */
    SOCKET Accept(uint32_t& outPeerIpV4);

    /**
     * @brief UDP を1件読む
     * @param buffer 書き込み先
     * @param capacity buffer の大きさ
     * @param outSize 読んだバイト数（Received の時だけ使える）
     * @param outFrom 送り元（Received の時だけ使える）
     * @return 読めたか、もう無いか、この1件を飛ばしたか、失敗したか
     */
    ReceiveResult ReceiveDatagram(char* buffer, int capacity, int& outSize, sockaddr_in& outFrom);

    /**
     * @brief UDP を1件送る
     * @param data 送るデータ
     * @param size バイト数
     * @param to 送り先
     */
    void SendDatagram(const void* data, int size, const sockaddr_in& to);

private:
    bool m_isStarted = false; ///< SocketPlatform::Startup が成功したか（Cleanup と対にする）
    SOCKET m_tcpListenSocket = INVALID_SOCKET;
    SOCKET m_udpSocket = INVALID_SOCKET;

    bool OpenUdp(uint16_t port);       ///< UDP を作り、非ブロッキングにしてポートに結びつける
    bool OpenTcpListen(uint16_t port); ///< TCP の待ち受けを作り、ポートに結びつけて待ち受けを始める
};