#include "Network/Transport/WinsockScope.h"

bool WinsockScope::Startup()
{
    if (m_isStarted) return true;

    WSADATA wsaData;
    if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0) return false;

    m_isStarted = true;
    return true;
}

void WinsockScope::Shutdown()
{
    if (!m_isStarted) return;

    WSACleanup();
    m_isStarted = false;
}