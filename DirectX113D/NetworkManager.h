#pragma once
#include <winsock2.h>

#include <ws2tcpip.h>
#include <cstdint>
#include <string>
#include <vector>
#include <map>

#include "NetworkPacket.h"

// Windowsの通信ライブラリをリンクする
#pragma comment(lib, "ws2_32.lib")

/**
 * @brief UDPソケット通信を管理するクラス
 *
 * Winsockの初期化、UDPソケットの作成、バインド、および非同期（ノンブロッキング）設定を行います。
 * ゲームループを止めずにリアルタイム通信を行うための基盤となります。
 */
class NetworkManager
{
private:
    SOCKET m_socket;        // UDP通信に使用するソケット
    bool m_isInitialized;   // 初期化が成功しているかどうかのフラグ
    uint32_t m_outSequence; // 送信したパケットの連番を数えるカウンター

    // クライアントIDごとの最新シーケンス番号を管理するリスト
    std::map<uint8_t, uint32_t> m_clientSequences;

public:
    NetworkManager();
    ~NetworkManager();

    /**
     * @brief Winsockの初期化とUDPソケットのセットアップを行う
     *
     * @param port 自分のPCでパケットを待ち受ける（受信する）ポート番号
     * @return true 初期化成功
     * @return false 初期化失敗（エラーログがコンソールに出力されます）
     */
    bool Init(uint16_t port);

    /**
     * @brief ソケットを閉じ、Winsockのリソースを解放する
     */
    void Release();

    /**
     * @brief 受信したUDPパケットの順序を検証し、処理または破棄を行う
     *
     * @param packet 受信した車両アップデートパケット
     * @return true パケットが最新であり、座標更新処理を受け付けた場合
     * @return false パケットが古く（遅延・順序逆転）、破棄された場合
     */
    bool ProcessReceivedPacket(const PacketCarUpdate& packet);

    /**
       * @brief 任意のパケット構造体をUDPで送信するテンプレート関数
       * @details
       * パケットの構造体の型 `T` からサイズを自動計算し、送信処理を行います。
       * 今後新しい種類のパケット（チャットやアイテムなど）を追加した際も、
       * NetworkManagerクラスを一切変更せずに、この関数一つで全ての送信に対応できます（単一責任の原則）。
       *
       * @tparam T 送信するパケット構造体の型
       * @param targetIP 送信先のIPアドレス（例: "127.0.0.1"）
       * @param targetPort 送信先のポート番号（サーバーが待ち受けているポート）
       * @param packet 送信するパケット構造体のデータ
       * @return true 送信成功
       * @return false ソケットエラー、または初期化されていない場合
       */
    template <typename T>
    bool SendPacket(const std::string& targetIP, uint16_t targetPort, const T& packet)
    {
        if (!m_isInitialized || m_socket == INVALID_SOCKET) return false;

        sockaddr_in destAddr;
        destAddr.sin_family = AF_INET;
        destAddr.sin_port = htons(targetPort);
        inet_pton(AF_INET, targetIP.c_str(), &destAddr.sin_addr);

        int result = sendto(m_socket, reinterpret_cast<const char*>(&packet), sizeof(T), 0, (struct sockaddr*)&destAddr, sizeof(destAddr));
        return (result != SOCKET_ERROR);
    }

    /**
     * @brief ソケットに届いているすべてのUDPパケットを受信する
     *
     * ノンブロッキングで動作し、届いているパケットがなくなるまでループして取得します。
     * 取得したデータはパケットの種類（PacketType）に応じて分類されます。
     *
     * @param outPackets 受信して検証に合格した車両アップデートパケットを格納するリスト
     * @param outHitEvents 受信した衝突（ヒット）イベントパケットを格納するリスト
     * @param outReadyEvents 受信した準備完了（Ready）パケットを格納するリスト
     */
    void ReceivePackets(std::vector<PacketCarUpdate>& outPackets, std::vector<PacketHitEvent>& outHitEvents, std::vector<PacketReady>& outReadyEvents);

    // ※ 送信(Send)・受信(Receive)の関数は次のタスクでここに追加します！
};