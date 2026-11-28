/**
 * @file LogConsole.h
 * @brief std::cout のログを、画面の中にも表示する
 * @details
 * std::cout の出力先をこのクラスに差し替え、元のコンソールへもそのまま流しながら、最近の行を覚えておく。
 * 今ある std::cout の行は1つも書き換えずに、ゲーム画面の下へログを出せる
 */
#pragma once
#include <imgui.h>

#include <deque>
#include <mutex>
#include <streambuf>
#include <string>

class LogConsole : public std::streambuf
{
public:
    /// @brief インスタンスを取得する（std::cout と同じく、プロセスに1つだけ）
    static LogConsole& Instance();

    ~LogConsole() override;

    /// @brief std::cout の出力先をこのクラスに差し替える（起動直後に1回呼ぶ）
    void Install();

    /// @brief std::cout の出力先を元に戻す（終了時に呼ぶ）
    void Uninstall();

    /// @brief 覚えている行をすべて消す
    void Clear();

    /// @brief ログの一覧と操作ボタンを描く（ウィンドウの位置と大きさは呼び出し側が決める）
    void DrawContents();

protected:
    int_type overflow(int_type ch) override;                                  ///< 1文字ずつ書かれた時
    std::streamsize xsputn(const char* text, std::streamsize count) override; ///< まとめて書かれた時
    int sync() override;                                                      ///< std::endl などで書き出しを求められた時

private:
    static constexpr size_t MAX_LINES = 500; ///< 覚えておく行数（古いものから捨てる）

    std::streambuf* m_original = nullptr; ///< 元の std::cout の出力先（ここにもそのまま流す）
    std::deque<std::string> m_lines;      ///< 書き終わった行
    std::string m_pendingLine;            ///< 改行がまだ来ていない書きかけの行
    std::mutex m_mutex;                   ///< 別のスレッドから書かれても、行が混ざらないように
    ImGuiTextFilter m_filter;             ///< 絞り込み
    bool m_autoScroll = true;             ///< 新しい行が来たら一番下まで送るか

    LogConsole() = default;
    LogConsole(const LogConsole&) = delete;
    LogConsole& operator=(const LogConsole&) = delete;

    /**
     * @brief 書かれた文字を元の出力先へ流し、行に分けて覚える
     * @param text 書かれた文字
     * @param count 文字数
     */
    void Append(const char* text, std::streamsize count);
};