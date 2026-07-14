#include <iostream>
#include "NetworkPacket.h"

/**
 * @brief 受信したUDPパケットの順序を検証し、処理または破棄を行う
 *
 * UDP通信特有のパケット順序逆転やロスを検出します。
 * 自分が保持している最新のシーケンス番号より古いパケットが届いた場合は破棄し、
 * ネットワーク警告としてログを出力します。
 *
 * @param packet 受信した車両アップデートパケット
 * @return true パケットが最新であり、座標更新処理を受け付けた場合
 * @return false パケットが古く（遅延・順序逆転）、破棄された場合
 */
bool ProcessReceivedPacket(const PacketCarUpdate& packet)
{
    // 最後に正常に受け取ったシーケンス番号を保持（※実際はクライアントIDごとに保持します）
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
        std::cout << "[Network Warning] 遅延パケットを破棄しました。"
            << " ClientID: " << (int)packet.clientId
            << ", Seq: " << packet.sequence
            << " (Current Latest: " << lastReceivedSeq << ")\n";

        return false;
    }
}