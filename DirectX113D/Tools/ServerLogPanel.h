/**
 * @file ServerLogPanel.h
 * @brief サーバーのコンソールのログを、ゲーム画面の下のパネルに出す（カウンターストライクのコンソールでサーバーのメッセージを読むのと同じ）
 * @details
 * 見た目と操作は「ログ」タブ（LogConsole）とそろえる（クリア・自動で一番下へ・絞り込み）。
 * 不正対策やなりすましの行は赤、警告は黄色にする。
 * 「クリア」は、届いた行を消さずに「ここまでは見た」を覚えるだけ（ためているのは通信の層なので、画面の側からは変えない）
 */
#pragma once
#include <imgui.h>

#include <cstddef>

class ServerLogInbox;

class ServerLogPanel
{
public:
    /**
     * @brief ログの一覧と操作ボタンを描く（ウィンドウの位置と大きさは呼び出し側が決める）
     * @param inbox 届いたログ（オフラインなら nullptr）
     */
    void DrawContents(const ServerLogInbox* inbox);

private:
    ImGuiTextFilter m_filter;    ///< 絞り込み
    bool m_autoScroll = true;    ///< 新しい行が来たら一番下まで送るか
    size_t m_clearedUpTo = 0;    ///< 「クリア」を押した時点の、届いた行の総数（これより前の行は出さない）
};
