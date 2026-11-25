/**
 * @brief WSAStartup / WSACleanup の呼び出しをRAIIで1対1に保証するヘルパークラス
 * @details
 * Winsockは参照カウント方式のため、Startupした回数だけCleanupしないとリークします。
 * 手動で対にする書き方はエラーで途中returnした経路で必ず漏れが発生するため、
 * 解放をデストラクタに任せることで、漏れを構造的に発生させない設計にしています。
 */
#pragma once
#include <winsock2.h>

#pragma comment(lib, "ws2_32.lib")

class WinsockScope
{
private:
    bool m_isStarted = false; ///< WSAStartupに成功しているか

public:
    WinsockScope() = default;

    /**
     * @brief どの経路を通っても必ず解放されるようにデストラクタで後始末する
     */
    ~WinsockScope() { Shutdown(); }

    // 二重解放を防ぐためコピー・ムーブを禁止する
    WinsockScope(const WinsockScope&) = delete;
    WinsockScope& operator=(const WinsockScope&) = delete;
    WinsockScope(WinsockScope&&) = delete;
    WinsockScope& operator=(WinsockScope&&) = delete;

    /**
     * @brief Winsockを初期化する
     * @details 既に初期化済みの場合は何もしないため、多重呼び出しをしても参照カウントは増えません。
     * @return 初期化に成功していれば true
     */
    bool Startup();

    /**
     * @brief Winsockを解放する
     * @details Startupしていない状態で呼ばれても安全に無視されます。
     */
    void Shutdown();

    bool IsStarted() const { return m_isStarted; }
};