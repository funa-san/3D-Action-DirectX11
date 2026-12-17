/**
 * @file ReplayReceiver.h
 * @brief 記録したパケットを、記録した時刻に「届いた」ことにする受信元（リプレイ用）
 * @details
 * ソケットの代わりにファイルから届くだけで、その先はゲーム本編と同じ RemoteCarSync を通す
 * （古いパケットを捨てる・ゲームの型に直す、も本編と同じコード）。
 * その上に人工の遅れやロス（NetworkDiagnostics）を足して、同じ通信で「回線がもっと悪かったら」を見比べられる。
 * 使い方は2通り。
 * - 他車：届いたパケットを、届いた時刻に流す（本物の回線で届いたまま）
 * - 相手の画面での自車：送ったパケットを、相手に届くまでの時間（基本の遅れ）だけ遅らせて流す
 * 時刻は「GOからのミリ秒」を、そのまま再生のローカル時刻として使う。
 */
#pragma once
#include "Game/Replay/ReplayData.h"
#include "Network/Sync/RemoteCarSync.h"
#include "Network/Session/ClockSync.h"
#include "Network/Session/LobbyRoom.h"
#include "Network/Diagnostics/NetworkDiagnostics.h"
#include "Game/RemoteCar/PredictionErrorMeter.h"

#include <cstddef>
#include <cstdint>
#include <vector>

class ReplayReceiver
{
public:
    /**
     * @brief 流すパケットを渡す（パケットは呼び出し側が持ち、再生中は残しておく）
     * @param packets 流すパケット（時刻の早い順）
     * @param goServerMs GOのサーバー時刻（パケットの送信時刻はサーバー時計なので、届いた時の遅れを本編と同じ式で求めるのに使う）
     */
    void Init(const std::vector<ReplayPacket>& packets, uint32_t goServerMs);

    /// @brief 最初から流し直す（悪い回線の設定と基本の遅れは残す）
    void Restart();

    /**
     * @brief 今の時刻までに届いたパケットを流し、反映時刻が来た他車の状態を取り出す
     * @param nowMs 再生中の時刻（GOからのミリ秒。前のフレームより戻してはいけない。戻す時は Restart から）
     * @param out 取り出した状態を足す先
     */
    void Receive(int32_t nowMs, std::vector<RemoteCarState>& out);

    /**
     * @brief どのパケットにも足す、基本の遅れを決める（送ったパケットを「相手に届いた」ことにする時に使う）
     * @param delayMs 遅れ（0 以上）
     */
    void SetBaseDelayMs(int delayMs) { m_baseDelayMs = (delayMs > 0) ? delayMs : 0; }

    /// @brief 基本の遅れ
    int GetBaseDelayMs() const { return m_baseDelayMs; }

    /// @brief 先読みのずれと一緒に残す条件（再生で足している遅れとロス）
    PredictionErrorMeter::Conditions GetConditions() const;

    /// @brief 悪い回線のスライダーと、再生の受信の数字を描く
    void DrawGUI();

    /// @brief 流すパケットに出てくる車のID（ID の小さい順）
    const std::vector<uint8_t>& GetCarIds() const { return m_carIds; }

private:
    const std::vector<ReplayPacket>* m_packets = nullptr; ///< 流すパケット（持ち主は呼び出し側）
    size_t m_nextPacketIndex = 0;       ///< 次に「届く」パケット
    int m_baseDelayMs = 0;              ///< どのパケットにも足す遅れ

    RemoteCarSync m_sync;               ///< 本編と同じ受信の処理
    ClockSync m_clock;                  ///< 決まった時差の時計（再生の時刻 + GOのサーバー時刻 = 記録した時のサーバー時刻）
    LobbyRoom m_room;                   ///< パケットに出てくる人（途中で抜けた人の車は、届かなくなって2秒で消える）
    NetworkDiagnostics m_impairment;    ///< 記録に足す悪い回線

    std::vector<uint8_t> m_carIds;      ///< パケットに出てくる車のID
    int m_deliveredCount = 0;           ///< 流したパケットの数
    int m_droppedCount = 0;             ///< 足したロスで落とした数
};