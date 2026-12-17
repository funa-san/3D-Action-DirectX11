/**
 * @file ServerLogInbox.h
 * @brief サーバーから届いたコンソールのログをためる（通信の層）
 * @details
 * サーバーは std::cout に出した行を、入室した人へ TCP で送ってくる（IP アドレスはサーバー側で伏せてある）。
 * ここでは届いた順にためるだけ。古い行から捨てる。描くのは画面の側（ServerLogPanel）
 */
#pragma once
#include <cstddef>
#include <deque>
#include <string>

class ServerLogInbox
{
public:
    static constexpr size_t MAX_LINES = 500; ///< ためておく行数（古いものから捨てる）

    /// @brief 届いた1行を足す
    void Add(std::string line);

    /// @brief ためている行（古い順）
    const std::deque<std::string>& GetLines() const { return m_lines; }

    /// @brief これまでに届いた行の総数（捨てた行も数える。画面の「クリア」で、どこまで見たかを覚えるのに使う）
    size_t GetTotalCount() const { return m_totalCount; }

private:
    std::deque<std::string> m_lines;
    size_t m_totalCount = 0;
};
