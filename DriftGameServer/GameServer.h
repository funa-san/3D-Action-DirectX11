/**
 * @file GameServer.h
 * @brief 専用サーバーの本体（担当ごとのクラスを持ち、1ティックで呼ぶ順番だけを決める）
 * @details
 * 入室・開始・GO の時刻・着順・切断はサーバーが決め、車の座標は検証してから中継する。
 * 中身は担当ごとに分けてある
 * - ServerSockets   : Winsock と、UDP・TCP の待ち受けソケット
 * - ClientSessions  : 接続中の人の一覧（受信・生存確認・切断）
 * - RoomDirectory   : サーバーへの入室と部屋の案内（部屋は ROOM_COUNT 個。中に部屋ごとの MatchRoom と MatchController）
 * - ProgressTrail   : 中継した座標の進行度の履歴（アイテムの請求を確かめる。通信を知らない）
 * - ReliableLinks   : 各クライアントとの RUDP（アイテムの知らせ。番号・確認・送り直し）
 * - UdpRelay        : UDP の本人確認・Ping への返事・車の状態の検証と、同じ部屋の人への中継
 * - ServerLogTap    : コンソールに出したログを行ごとにためる（入室した人のゲーム画面にも送る）
 */
#pragma once
#include "Connection/SocketPlatform.h"
#include <cstdint>
#include <optional>
#include "Connection/ClientSessions.h"
#include "Validation/ProgressTrail.h"
#include "Connection/ReliableLinks.h"
#include "Room/RoomDirectory.h"
#include "Connection/ServerLogTap.h"
#include "Connection/ServerSockets.h"
#include "Connection/UdpRelay.h"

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
     * @param itemTransport アイテムの知らせを RUDP と TCP のどちらで送るか（ふだんは RUDP。比べる時だけ TCP）
     * @param checksCourse コースを本当に走ったかを確かめるか（円を走る DriftBot とは一緒に使えない）
     * @return 開けたら true
     */
    bool Init(uint16_t port, std::optional<uint32_t> officialCarParamsHash, ItemTransport itemTransport = ItemTransport::Rudp,
        bool checksCourse = false);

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
    bool m_checksCourse = false; ///< コースを本当に走ったかを確かめるか（起動時の表示に使う）

    // メンバーは宣言した順に作られ、逆の順に壊される。
    // ログの横取りを一番先に作って一番後に壊すので、ほかの担当が壊れる時に出すログも元のコンソールに残る
    ServerLogTap m_logTap;                                    ///< コンソールに出したログ（クライアントにも送る）

    // ソケットをその次に作って、その前に壊すので、接続を全部閉じてからソケットを使い終える（Windows は WSACleanup）
    ServerSockets m_sockets;                                  ///< 待ち受けのソケット
    ClientSessions m_sessions;                                ///< 接続中の人の一覧
    ProgressTrail m_trail;                                     ///< 中継した座標の進行度の履歴（UdpRelay が書き、各部屋の MatchController が読む）
    ReliableLinks m_reliable;                                  ///< 各クライアントとの RUDP（部屋の担当が預け、UdpRelay が送る）
    CarMotionVerifier m_motion;                                ///< 届いた車の状態を同じ物理で計算し直す（UdpRelay が渡し、各部屋の MatchController がレースごとに集計を出す）
    RoomDirectory m_rooms{ m_sessions, m_trail, m_reliable, m_motion };              ///< 入室と部屋の案内（部屋ごとの試合も持つ）
    UdpRelay m_udp{ m_sockets, m_sessions, m_rooms, m_trail, m_reliable, m_motion }; ///< UDP の本人確認と、同じ部屋の人への中継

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