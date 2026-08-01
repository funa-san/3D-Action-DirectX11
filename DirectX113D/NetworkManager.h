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
     * @brief 自車の座標や状態（PacketCarUpdate）をUDPで送信する
     *
     * 毎フレーム呼び出されることを想定しています。パケットの連番（sequence）は
     * この関数内で自動的に加算されてから送信されます。
     *
     * @param targetIP 送信先のIPアドレス（例: "127.0.0.1" は自分のPC）
     * @param targetPort 送信先のポート番号（サーバーが待ち受けているポート）
     * @param packet 送信するパケット構造体のデータ
     * @return true 送信成功
     * @return false ソケットエラー、または初期化されていない場合
     */
    bool SendCarUpdate(const std::string& targetIP, uint16_t targetPort, PacketCarUpdate& packet);
    
    /**
     * @brief 準備完了（Ready）イベントを特定のターゲットに送信する
     *
     * ロビー画面で自身の準備が完了した際、相手に対して「準備OK」の合図を送ります。
     *
     * @param targetIP 送信先のIPアドレス（例: "127.0.0.1"）
     * @param targetPort 送信先のポート番号
     * @param packet 送信する準備完了イベントのデータ
     * @return true 送信成功
     * @return false ソケットエラー、または初期化されていない場合
     */
    bool SendHitEvent(const std::string& targetIP, uint16_t targetPort, const PacketHitEvent& packet);

    // Readyパケットを送信する関数
    bool SendReady(const std::string& targetIP, uint16_t targetPort, const PacketReady& packet);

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