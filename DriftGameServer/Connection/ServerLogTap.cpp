#include "Connection/ServerLogTap.h"

#include <iostream>

namespace
{
    /**
     * @brief text[pos] から「1〜3桁の数字」が続く長さを数える
     * @return 数字の桁数（0 なら数字ではない。4桁以上なら 0 を返す）
     */
    size_t CountOctetDigits(std::string_view text, size_t pos)
    {
        size_t count = 0;
        while (pos + count < text.size() && text[pos + count] >= '0' && text[pos + count] <= '9')
        {
            ++count;
            if (count > 3) return 0;
        }
        return count;
    }

    /**
     * @brief text[pos] から IPv4 アドレス（数字.数字.数字.数字）が始まるなら、その長さを返す
     * @return 長さ（始まらなければ 0）
     */
    size_t MatchIpV4(std::string_view text, size_t pos)
    {
        size_t end = pos;
        for (int octet = 0; octet < 4; ++octet)
        {
            if (octet > 0)
            {
                if (end >= text.size() || text[end] != '.') return 0;
                ++end;
            }
            const size_t digits = CountOctetDigits(text, end);
            if (digits == 0) return 0;
            end += digits;
        }

        // 後ろにまだ数字か「.数字」が続くなら、バージョン番号など別の物なので伏せない
        if (end < text.size() && text[end] >= '0' && text[end] <= '9') return 0;
        if (end + 1 < text.size() && text[end] == '.' && text[end + 1] >= '0' && text[end + 1] <= '9') return 0;
        return end - pos;
    }
}

ServerLogTap::~ServerLogTap()
{
    // std::cout が壊れたこのクラスを指したままにならないよう、必ず戻す
    Uninstall();
}

void ServerLogTap::Install()
{
    if (m_original != nullptr) return;
    m_original = std::cout.rdbuf(this);
}

void ServerLogTap::Uninstall()
{
    if (m_original == nullptr) return;
    std::cout.rdbuf(m_original);
    m_original = nullptr;
}

std::vector<std::string> ServerLogTap::TakeNewLines()
{
    std::vector<std::string> lines;
    lines.swap(m_newLines);
    return lines;
}

std::string ServerLogTap::RedactIpAddresses(std::string_view line)
{
    std::string result;
    result.reserve(line.size());

    size_t pos = 0;
    while (pos < line.size())
    {
        // 数字の途中（例：123.4.5.6.7 の 23...）からは見ない。区切りの直後からだけ IP を探す
        const bool isWordStart = (pos == 0) || (!(line[pos - 1] >= '0' && line[pos - 1] <= '9') && line[pos - 1] != '.');
        const size_t length = isWordStart ? MatchIpV4(line, pos) : 0;
        if (length > 0)
        {
            result += "*.*.*.*";
            pos += length;
            continue;
        }
        result += line[pos];
        ++pos;
    }
    return result;
}

ServerLogTap::int_type ServerLogTap::overflow(int_type ch)
{
    if (traits_type::eq_int_type(ch, traits_type::eof())) return traits_type::not_eof(ch);

    const char c = traits_type::to_char_type(ch);
    Append(&c, 1);
    return ch;
}

std::streamsize ServerLogTap::xsputn(const char* text, std::streamsize count)
{
    Append(text, count);
    return count;
}

int ServerLogTap::sync()
{
    return (m_original != nullptr) ? m_original->pubsync() : 0;
}

void ServerLogTap::Append(const char* text, std::streamsize count)
{
    // 元のコンソールにもそのまま出す（サーバーの画面の見え方は変わらない）
    if (m_original != nullptr) m_original->sputn(text, count);

    bool hasFinishedLine = false;
    for (std::streamsize i = 0; i < count; ++i)
    {
        const char c = text[i];
        if (c == '\n')
        {
            FinishLine();
            hasFinishedLine = true;
        }
        else if (c != '\r')
        {
            m_pendingLine += c;
        }
    }

    // 1行書き終えたら、元の出力先へすぐ書き出す。
    // 出力をファイルに向けると（DriftGameServer.exe > log.txt や、Linux のサービスとして動かす時）、
    // 溜めてから書くので、レースの途中や、落ちた時のログがファイルに残らない
    if (hasFinishedLine && m_original != nullptr) m_original->pubsync();
}

void ServerLogTap::FinishLine()
{
    std::string line = RedactIpAddresses(m_pendingLine);
    m_pendingLine.clear();

    m_history.push_back(line);
    while (m_history.size() > HISTORY_LINES) m_history.pop_front();

    m_newLines.push_back(std::move(line));
}
