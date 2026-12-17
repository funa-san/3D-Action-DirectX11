/**
 * @file NetworkNoticeUI.h
 * @brief 切断・入室拒否などの通信に関する通知を画面中央に表示する
 * @details ロビーとレースで同じ表示を使うため、1か所にまとめています。
 */
#pragma once
#include <cstdint>

enum class ConnectionState;
enum class JoinRejectReason : uint8_t;

namespace NetworkNoticeUI
{
    /// @brief 接続そのものに失敗したときの通知文
    inline constexpr const char* CONNECT_FAILED_TEXT = "サーバーに接続できませんでした。";

    /**
     * @brief 接続状態に応じた通知文を返す
     */
    const char* ToMessageText(ConnectionState state, JoinRejectReason reason);

    /**
     * @brief 通知ウィンドウを画面中央に描画する（ImGuiのフレーム内で呼ぶこと）
     * @param message 知らせる内容
     * @param hint 操作案内（不要なら nullptr）
     */
    void Draw(const char* message, const char* hint);
}