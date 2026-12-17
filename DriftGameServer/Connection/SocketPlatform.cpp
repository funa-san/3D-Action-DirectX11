#include "Connection/SocketPlatform.h"

namespace SocketPlatform
{
    bool Startup()
    {
#ifdef _WIN32
        WSADATA wsaData;
        return WSAStartup(MAKEWORD(2, 2), &wsaData) == 0;
#else
        // Linux は、相手が切った TCP に送ると SIGPIPE が来て、何もしなければサーバーごと終わる。
        // 無視すれば send がエラー（EPIPE）を返すだけになり、Windows と同じく「その1人を切る」で済む
        std::signal(SIGPIPE, SIG_IGN);
        return true;
#endif
    }

    void Cleanup()
    {
#ifdef _WIN32
        WSACleanup();
#endif
    }

    void Close(SOCKET target)
    {
#ifdef _WIN32
        closesocket(target);
#else
        close(target);
#endif
    }

    void ShutdownSend(SOCKET target)
    {
#ifdef _WIN32
        shutdown(target, SD_SEND);
#else
        shutdown(target, SHUT_WR);
#endif
    }

    bool SetNonBlocking(SOCKET target)
    {
#ifdef _WIN32
        u_long nonBlockingMode = 1;
        return ioctlsocket(target, FIONBIO, &nonBlockingMode) == 0;
#else
        const int flags = fcntl(target, F_GETFL, 0);
        return flags != -1 && fcntl(target, F_SETFL, flags | O_NONBLOCK) != -1;
#endif
    }

    int LastError()
    {
#ifdef _WIN32
        return WSAGetLastError();
#else
        return errno;
#endif
    }

    bool IsWouldBlock(int error)
    {
#ifdef _WIN32
        return error == WSAEWOULDBLOCK;
#else
        return error == EWOULDBLOCK || error == EAGAIN;
#endif
    }

    bool IsPeerGone(int error)
    {
#ifdef _WIN32
        return error == WSAECONNRESET;
#else
        return error == ECONNREFUSED || error == ECONNRESET;
#endif
    }

    int SelectCount(SOCKET maxSocket)
    {
#ifdef _WIN32
        (void)maxSocket;
        return 0;
#else
        return maxSocket + 1;
#endif
    }
}
