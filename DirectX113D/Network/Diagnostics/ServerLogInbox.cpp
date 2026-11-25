#include "Network/Diagnostics/ServerLogInbox.h"

#include <utility>

void ServerLogInbox::Add(std::string line)
{
    m_lines.push_back(std::move(line));
    while (m_lines.size() > MAX_LINES) m_lines.pop_front();
    ++m_totalCount;
}
