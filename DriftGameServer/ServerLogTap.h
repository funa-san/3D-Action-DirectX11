/**
 * @file ServerLogTap.h
 * @brief サーバーの std::cout を横取りして、行ごとにためる（クライアントのゲーム画面にも送るため）
 * @details
 * クライアントの LogConsole と同じ仕組み。std::cout の出力先をこのクラスに差し替え、元のコンソールへもそのまま流す。
 * 今ある std::cout の行は1つも書き換えずに、ログを配れる。
 * ほかのプレイヤーにも配るので、IP アドレスに見える所は伏せてからためる。
 * 送るのは GameServer（このクラスはソケットを知らない）
 */
#pragma once
#include <deque>
#include <streambuf>
#include <string>
#include <string_view>
#include <vector>

class ServerLogTap : public std::streambuf
{
public:
    static constexpr size_t HISTORY_LINES = 100; ///< 新しく入った人に送る、最近の行の数

    ServerLogTap() = default;
    ~ServerLogTap() override;

    // std::cout の出力先になるので、コピーしない
    ServerLogTap(const ServerLogTap&) = delete;
    ServerLogTap& operator=(const ServerLogTap&) = delete;

    /// @brief std::cout の出力先をこのクラスに差し替える（起動のはじめに1回呼ぶ）
    void Install();

    /// @brief std::cout の出力先を元に戻す（壊れる前に必ず戻す。デストラクタでも呼ぶ）
    void Uninstall();

    /**
     * @brief まだ配っていない行を取り出す
     * @return 書き終わった行（IP は伏せてある。改行は含まない）
     */
    std::vector<std::string> TakeNewLines();

    /// @brief 最近の行（新しく入った人に、それまでの流れを見せるため）
    const std::deque<std::string>& GetHistory() const { return m_history; }

    /**
     * @brief IP アドレスに見える所（数字.数字.数字.数字）を *.*.*.* にする
     * @param line ログ1行
     * @return 伏せた行
     */
    static std::string RedactIpAddresses(std::string_view line);

protected:
    int_type overflow(int_type ch) override;                                  ///< 1文字ずつ書かれた時
    std::streamsize xsputn(const char* text, std::streamsize count) override; ///< まとめて書かれた時
    int sync() override;                                                      ///< std::endl などで書き出しを求められた時

private:
    std::streambuf* m_original = nullptr; ///< 元の std::cout の出力先（ここにもそのまま流す）
    std::string m_pendingLine;            ///< 改行がまだ来ていない書きかけの行
    std::vector<std::string> m_newLines;  ///< まだ配っていない行
    std::deque<std::string> m_history;    ///< 最近の行

    /// @brief 書かれた文字を元の出力先へ流し、行に分けてためる
    void Append(const char* text, std::streamsize count);

    /// @brief 1行書き終わった
    void FinishLine();
};
