/**
 * @file SocketPlatform.h
 * @brief ソケットの OS ごとの違いを1か所に閉じ込める（Windows の Winsock と、Linux の BSD ソケット）
 * @details
 * ゲームサーバーは Linux で動かすことが多い（画面が要らない・ライセンス代がかからない・コンテナに入れやすい）。
 * Winsock と BSD ソケットは関数の形はほぼ同じで、違うのは次の所だけなので、ここで吸収する。
 *   - ソケットの型と「無効」「失敗」の値（Windows は SOCKET / INVALID_SOCKET / SOCKET_ERROR、Linux は int と -1）
 *   - 始める・終える手続き（Windows だけ WSAStartup / WSACleanup が要る）
 *   - 閉じる関数（closesocket / close）、非ブロッキングの設定（ioctlsocket / fcntl）
 *   - エラーの取り方（WSAGetLastError / errno）と、その値（WSAEWOULDBLOCK / EWOULDBLOCK など）
 *   - アドレスの長さの型（int / socklen_t）
 *   - select に渡す数（Windows は無視、Linux は見張る中で一番大きい番号＋1）
 * ほかのファイルは SOCKET・INVALID_SOCKET・SOCKET_ERROR の名前のまま書き、OS の違いはこの関数で呼び分ける
 */
#pragma once

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <cerrno>
#include <csignal>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>

/// @brief Linux ではソケットはただの番号（ファイル記述子）。名前を Windows に合わせ、ほかのファイルを OS ごとに書き分けない
using SOCKET = int;
constexpr SOCKET INVALID_SOCKET = -1;
constexpr int SOCKET_ERROR = -1;
#endif

namespace SocketPlatform
{
#ifdef _WIN32
    using AddressLength = int; ///< accept・recvfrom に渡すアドレスの長さの型
#else
    using AddressLength = socklen_t;
#endif

    /**
     * @brief ソケットを使い始める（Windows は Winsock を始める。Linux は切れた相手への送信でプロセスが落ちないようにする）
     * @return 始められたら true
     */
    bool Startup();

    /// @brief ソケットを使い終える（Startup が成功した時だけ呼ぶ）
    void Cleanup();

    /// @brief ソケットを閉じる
    void Close(SOCKET target);

    /// @brief 送る向きだけ閉じる（送り残しを相手に届けてから閉じるため）
    void ShutdownSend(SOCKET target);

    /// @brief ソケットを非ブロッキングにする（届いていない時に待たずに戻る）
    bool SetNonBlocking(SOCKET target);

    /// @brief 直前のソケットの関数のエラー番号（ログに出す用）
    int LastError();

    /// @brief 「今は読める・送れるものが無い」だけのエラーか（非ブロッキングでは、エラーではなく待つ合図）
    bool IsWouldBlock(int error);

    /// @brief UDP で、前に送った相手がもういない知らせか（その1件を捨てれば、続きは読める）
    bool IsPeerGone(int error);

    /**
     * @brief select に渡す数（見張るソケットの中で一番大きい番号＋1）
     * @details Windows は使わない（0 でよい）。Linux は番号の小さい順に見るので、ここまで見てと伝える
     */
    int SelectCount(SOCKET maxSocket);
}
