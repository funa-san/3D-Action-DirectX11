/**
 * @file GameServer.h
 * @brief 専用サーバーの本体（担当ごとのクラスを持ち、1ティックで呼ぶ順番だけを決める）
 * @details
 * 入室・開始・GO の時刻・着順・切断はサーバーが決め、車の座標は検証してから中継する。
 * 中身は担当ごとに分けてある
 * - ServerSockets   : Winsock と、UDP・TCP の待ち受けソケット
 * - ClientSessions  : 接続中の人の一覧（受信・生存確認・切断）
 * - MatchRoom       : 部屋と試合の決まりごと（通信を知らない）
 * - ProgressTrail   : 中継した座標の進行度の履歴（アイテムの請求を確かめる。通信を知らない）
 * - MatchController : 試合に関わる TCP のやり取り（アイテムの取り合いも）と、GO・着順・退出の通知
 * - UdpRelay        : UDP の本人確認・Ping への返事・車の状態の検証と中継
 * - ServerLogTap    : コンソールに出したログを行ごとにためる（入室した人のゲーム画面にも送る）
 */
#pragma once
#include <winsock2.h>
#include <cstdint>
#include <optional>
#include "ClientSessions.h"
#include "MatchController.h"
#include "MatchRoom.h"
#include "ProgressTrail.h"
#include "ServerLogTap.h"
#include "ServerSockets.h"
#include "UdpRelay.h"

class GameServer
{
public:
    GameServer() = default;

    // 各担当がお互いを参照で持っているので、コピーしない
    GameServer(const GameServer&) = delete;
    GameServer& operator=(const GameServer&) = delete;

    /**
     * @brief ソケットを開き、部屋の決まりを設定する
     * @param port 待ち受けるポート（TCP と UDP で同じ番号）
     * @param officialCarParamsHash 公式の車の性能のハッシュ（空なら、最初に入った人の値が部屋の基準になる）
     * @return 開けたら true
     */
    bool Init(uint16_t port, std::optional<uint32_t> officialCarParamsHash);

    /// @brief メインループを回す（終了するまで戻らない）
    void Run();

    /**
     * @brief 1ティック分だけ進める（届くのを待つ → 読む → 時間で進む処理）
     * @details Run はこれを繰り返すだけ。結合テストは、同じスレッドでサーバーとクライアントを交互に進めるためにこれを呼ぶ
     * @param waitMs 何も届かない時に待つ上限
     * @return 続けられるなら true（select が失敗したら false）
     */
    bool Tick(long waitMs = TICK_INTERVAL_MS);

private:
    static constexpr long TICK_INTERVAL_MS = 50; ///< 何も届かなくても、この間隔で定期処理を回す

    uint16_t m_port = 0;

    // メンバーは宣言した順に作られ、逆の順に壊される。
    // ログの横取りを一番先に作って一番後に壊すので、ほかの担当が壊れる時に出すログも元のコンソールに残る
    ServerLogTap m_logTap;                                    ///< コンソールに出したログ（クライアントにも送る）

    // ソケット（Winsock）をその次に作って、その前に壊すので、接続を全部閉じてから WSACleanup される
    ServerSockets m_sockets;                                  ///< Winsock とソケット
    ClientSessions m_sessions;                                ///< 接続中の人の一覧
    MatchRoom m_room;                                         ///< 部屋と試合の状態
    ProgressTrail m_trail;                                    ///< 中継した座標の進行度の履歴（UdpRelay が書き、MatchController が読む）
    MatchController m_match{ m_room, m_sessions, m_trail };   ///< 試合の TCP のやり取り
    UdpRelay m_udp{ m_sockets, m_sessions, m_room, m_trail }; ///< UDP の本人確認と中継

    void PrintStartupInfo() const; ///< 起動時の設定を表示する

    /**
     * @brief 何か届くか、一定時間たつまで待つ
     * @param readfds 読めるようになったソケット（中で作り直す）
     * @param writefds 書けるようになったソケット（中で作り直す）
     * @param waitMs 待つ上限
     * @return 待てたら true（select が失敗したら false）
     */
    bool WaitForEvents(fd_set& readfds, fd_set& writefds, long waitMs) const;

    void AcceptNewClient(uint64_t nowMs);            ///< 新しい TCP 接続を受け取り、一覧に加える
    void OnSessionClosed(const TcpSession& session); ///< 切断した人を部屋と UDP から外す

    /**
     * @brief コンソールに出したログを、入室している人へ送る
     * @details 入室したばかりの人には、まずそれまでの最近の行を送る（新しい行と重ならないよう、先に新しい行を配ってから）
     */
    void ForwardServerLog();
};