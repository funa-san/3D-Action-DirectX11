#include "App/LocalServerLauncher.h"

#include <tlhelp32.h>
#include <cstdio>
#include <iostream>
#include <vector>

namespace
{
    constexpr const wchar_t* SERVER_EXE_NAME = L"DriftGameServer.exe";
}

LocalServerLauncher::~LocalServerLauncher()
{
    Stop();
}

bool LocalServerLauncher::StartIfNeeded(const std::string& serverIp, uint16_t serverPort, uint32_t carParamsHash, bool showWindow)
{
    if (m_process) return true;

    // ほかの PC のサーバーにつなぐ設定なら、この PC では起動しない
    if (serverIp != "127.0.0.1" && serverIp != "localhost")
    {
        std::cout << "[LocalServer] Server is " << serverIp << ". Not starting a local server." << std::endl;
        return false;
    }

    const std::wstring dir = GetExeDirectory();
    const std::wstring serverPath = dir + L"\\" + SERVER_EXE_NAME;
    if (GetFileAttributesW(serverPath.c_str()) == INVALID_FILE_ATTRIBUTES)
    {
        std::cout << "[LocalServer] DriftGameServer.exe is not next to the game. Not starting a local server." << std::endl;
        return false;
    }

    // もう動いているサーバー（もう1つ開いたゲームが起動したもの・自分で起動したもの）があれば、それにつなぐ
    if (IsProcessRunning(SERVER_EXE_NAME))
    {
        std::cout << "[LocalServer] DriftGameServer.exe is already running. Using it." << std::endl;
        return false;
    }

    // ゲームが終わったら（落ちた時も）サーバーも終わるように、ジョブに入れてから動かす
    m_job = CreateJobObjectW(nullptr, nullptr);
    if (!m_job) return false;

    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    if (!SetInformationJobObject(m_job, JobObjectExtendedLimitInformation, &limits, sizeof(limits)))
    {
        Stop();
        return false;
    }

    // 起動の仕方は DriftGameServer/main.cpp：[ポート] [公式の車の性能のハッシュ]
    wchar_t hashText[16] = {};
    swprintf_s(hashText, L"%08X", carParamsHash);
    std::wstring commandLine = L"\"" + serverPath + L"\" " + std::to_wstring(serverPort) + L" " + hashText;
    std::vector<wchar_t> commandBuffer(commandLine.begin(), commandLine.end());
    commandBuffer.push_back(L'\0');

    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    DWORD flags = CREATE_SUSPENDED; // ジョブに入れる前に動き出さないよう、止めた状態で作る
    if (showWindow)
    {
        // 開発中はサーバーのログを見たいので、最小化したコンソールを出す（ゲームの前には出さない）
        flags |= CREATE_NEW_CONSOLE;
        startup.dwFlags = STARTF_USESHOWWINDOW;
        startup.wShowWindow = SW_SHOWMINNOACTIVE;
    }
    else
    {
        flags |= CREATE_NO_WINDOW;
    }

    PROCESS_INFORMATION info{};
    if (!CreateProcessW(serverPath.c_str(), commandBuffer.data(), nullptr, nullptr, FALSE, flags,
        nullptr, dir.c_str(), &startup, &info))
    {
        std::cout << "[LocalServer] Failed to start DriftGameServer.exe (error " << GetLastError() << ")." << std::endl;
        Stop();
        return false;
    }

    if (!AssignProcessToJobObject(m_job, info.hProcess))
    {
        // ジョブに入れられないと、ゲームを閉じた後もサーバーが残る。それよりは起動しない方がよい
        TerminateProcess(info.hProcess, 0);
        CloseHandle(info.hThread);
        CloseHandle(info.hProcess);
        Stop();
        return false;
    }

    ResumeThread(info.hThread);
    CloseHandle(info.hThread);
    m_process = info.hProcess;

    std::cout << "[LocalServer] Started DriftGameServer.exe (port " << serverPort << ")." << std::endl;
    return true;
}

void LocalServerLauncher::Stop()
{
    // ジョブを閉じると、中のサーバーも終わる
    if (m_job)
    {
        CloseHandle(m_job);
        m_job = nullptr;
    }
    if (m_process)
    {
        CloseHandle(m_process);
        m_process = nullptr;
    }
}

std::wstring LocalServerLauncher::GetExeDirectory()
{
    std::vector<wchar_t> path(MAX_PATH);
    for (;;)
    {
        const DWORD length = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
        if (length == 0) return L".";
        if (length < path.size())
        {
            std::wstring full(path.data(), length);
            const size_t slash = full.find_last_of(L"\\/");
            return (slash == std::wstring::npos) ? L"." : full.substr(0, slash);
        }
        path.resize(path.size() * 2); // パスが長くて入りきらなかった
    }
}

bool LocalServerLauncher::IsProcessRunning(const wchar_t* exeName)
{
    const HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE) return false;

    PROCESSENTRY32W entry{};
    entry.dwSize = sizeof(entry);
    bool isRunning = false;
    for (BOOL ok = Process32FirstW(snapshot, &entry); ok; ok = Process32NextW(snapshot, &entry))
    {
        if (_wcsicmp(entry.szExeFile, exeName) == 0)
        {
            isRunning = true;
            break;
        }
    }
    CloseHandle(snapshot);
    return isRunning;
}
