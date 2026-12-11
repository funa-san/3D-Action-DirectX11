/**
 * @file LocalServerLauncher.h
 * @brief ゲームを起動した時に、同じフォルダーのゲームサーバーも一緒に起動する
 * @details
 * exe をダブルクリックするだけで遊べるようにするための部品。次の時だけ起動する。
 * - つなぐ先（network.json の serverIp）が、この PC（127.0.0.1 / localhost）
 * - ゲームの exe と同じフォルダーに DriftGameServer.exe がある
 * - サーバーがまだ動いていない（もう1つゲームを開いた時や、自分で起動した時は、そのサーバーを使う）
 *
 * 起動したサーバーは Windows のジョブに入れ、ゲームが終わると（落ちた時も）一緒に終わる。
 * 置いていかれたサーバーがポートをふさいで、次に起動できなくなることがない。
 * 同じ PC でゲームを2つ開いている時は、サーバーを起動した方を閉じるとサーバーも終わる
 */
#pragma once
#include <cstdint>
#include <string>
#include <windows.h>

class LocalServerLauncher
{
public:
    LocalServerLauncher() = default;
    ~LocalServerLauncher();

    LocalServerLauncher(const LocalServerLauncher&) = delete;
    LocalServerLauncher& operator=(const LocalServerLauncher&) = delete;

    /**
     * @brief 条件がそろっていればサーバーを起動する（起動しなくてもゲームは続ける）
     * @param serverIp つなぐ先（この PC の時だけ起動する）
     * @param serverPort サーバーに渡すポート（network.json と同じ値）
     * @param carParamsHash サーバーに渡す車の性能のハッシュ（同じ性能の人だけが入れる）
     * @param showWindow サーバーのコンソールを最小化して出すか（false なら出さない）
     * @return このゲームがサーバーを起動したら true
     */
    bool StartIfNeeded(const std::string& serverIp, uint16_t serverPort, uint32_t carParamsHash, bool showWindow);

    /// @brief 起動したサーバーを終わらせる（起動していなければ何もしない。二重に呼んでもよい）
    void Stop();

private:
    HANDLE m_job = nullptr;     ///< 起動したサーバーを入れたジョブ（閉じるとサーバーも終わる）
    HANDLE m_process = nullptr; ///< 起動したサーバーのプロセス

    /// @brief このゲームの exe があるフォルダー（末尾の \ なし）
    static std::wstring GetExeDirectory();

    /// @brief その名前のプロセスがもう動いているか
    static bool IsProcessRunning(const wchar_t* exeName);
};
